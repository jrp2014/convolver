// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-12: Convolver's window in VST3 hosts on Windows, the same window as on
// macOS (docs/use/plugin-window.md) built from Win32's standard
// controls, as the windows plan chose
// (docs/project/plans/2026-11-10-windows-linux-plugin-windows.md#the-win32-window).
// What it shows and what a user's action means come from the shared window
// model (portable/window_model.hpp), so both windows behave the same; this
// file keeps the controls and their layout.
//
// The host supplies the parent HWND and decides the window size. The
// editor requests a resize on attachment or a change of scale. It talks
// to the controller on the host's UI thread for parameter edits, reports
// and file loads.
//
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
//   (IAccPropServices, in editor_win_access.cpp), so Narrator and NVDA read "Gain" through UI
//   Automation; the Gain and Mix trackbars' values are their settings' ("-6
//   dB", "50% wet"), not their positions (VST3-33); the status is a word,
//   never only a colour.
#include "editor_win_target.hpp"

#include "editor_win.hpp"

#include "aligned_copy.hpp"
#include "comparison_view.hpp"
#include "editor.hpp"
#include "editor_win_access.hpp"
#include "editor_win_outputs.hpp"
#include "editor_win_plot.hpp"
#include "editor_win_resources.hpp"
#include "editor_win_shell.hpp"
#include "filter_set.hpp"
#include "host_log.hpp"
#include "outputs_view.hpp"
#include "pluginterfaces/base/keycodes.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "processor.hpp"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "recent_files.hpp"
#include "response_view.hpp"
#include "sound_files.hpp"
#include "utf8.hpp"
#include "window_model.hpp"
#include <windows.h>

#include <commctrl.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <functional>
#include <map>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#ifdef _MSC_VER
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shcore.lib") // GetDpiForMonitor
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
// PLUG-119: Wine puts a see-through child window in the wrong place.
bool under_wine() {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    return ntdll && GetProcAddress(ntdll, "wine_get_version");
}
struct MenuGuard {
    HMENU handle = nullptr;
    explicit MenuGuard(HMENU h = nullptr) : handle(h) {}
    MenuGuard(const MenuGuard&) = delete;
    MenuGuard& operator=(const MenuGuard&) = delete;
    ~MenuGuard() {
        if (handle)
            DestroyMenu(handle);
    }
    HMENU release() {
        HMENU h = handle;
        handle = nullptr;
        return h;
    }
};
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace convolver::view;
using namespace convolver::vst3::resources;

// In a menu or on a button, where an ampersand marks the letter to press.
std::wstring menu_words(const std::wstring& text) {
    std::wstring words;
    for (const wchar_t letter : text)
        words += letter == L'&' ? std::wstring(L"&&") : std::wstring(1, letter);
    return words;
}
std::wstring menu_words(const std::string& text) {
    return menu_words(wide(text));
}

// Layout in units of 1/96 inch. The window model supplies the dimensions
// shared with macOS. The rest are specific to Win32 controls.
constexpr double margin = layout::margin;
constexpr double inner = layout::inner;
constexpr double form_label = layout::form_label;
constexpr double form_gap = layout::form_gap;
constexpr double fact_label = layout::fact_label;
constexpr double padding = layout::padding;
constexpr double value_box = layout::value_box;
constexpr double column_gap = layout::column_gap;
constexpr double short_name = 104; // EDGE-2: Speakers' Name beside Response, 150 elsewhere.
constexpr double delay_menu = 84;
constexpr double unit_width = layout::unit_width;
constexpr double button_height = 23;
constexpr double box_height = 21; // A typed value's box.
constexpr double check_height = 17;
constexpr double trackbar_height = 26;
constexpr double ticked_trackbar_height = 32; // With room for a mark under it.
constexpr double dot = 10;                    // The status's dot.
constexpr double icon = 20;                   // The problems area's symbol.
// PLUG-119: Latency's menu: its words' inset and its arrow's width.
constexpr double quiet_inset = 4, quiet_arrow = 8;
// PLUG-111: Plot options' button, its arrow saying it drops a menu (U+25BC,
// which Segoe UI has).
constexpr std::size_t bar_index(Workspace workspace) {
    return static_cast<std::size_t>(std::ranges::find(workspaces, workspace) - workspaces.begin());
}
constexpr const wchar_t* options_title = L"Plot options \u25BC";
constexpr const wchar_t* example_title = L"Try an Example \u25BC";

// PLUG-124: the work area and effective scale of the monitor the window opens
// on, read before attachment (when no HWND exists yet).
struct MonitorMetrics {
    long work_width = 0;
    long work_height = 0;
    double scale = 1;
};
#ifdef CONVOLVER_TEST_DPI
win::TestMonitor test_monitor_{};
#endif
MonitorMetrics opening_monitor(double fallback_scale) {
    HWND front = GetForegroundWindow();
    DWORD process = 0;
    if (front)
        GetWindowThreadProcessId(front, &process);
    POINT pointer{};
    GetCursorPos(&pointer);
    const HMONITOR monitor = front && process == GetCurrentProcessId()
                                 ? MonitorFromWindow(front, MONITOR_DEFAULTTOPRIMARY)
                                 : MonitorFromPoint(pointer, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{};
    info.cbSize = sizeof info;
    RECT work{};
    if (GetMonitorInfoW(monitor, &info))
        work = info.rcWork;
    else
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    UINT dpi_x = 0, dpi_y = 0;
    MonitorMetrics metrics;
    metrics.work_width = work.right - work.left;
    metrics.work_height = work.bottom - work.top;
    metrics.scale =
        GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi_x, &dpi_y) == S_OK && dpi_x > 0
            ? dpi_x / 96.0
            : fallback_scale;
#ifdef CONVOLVER_TEST_DPI
    if (test_monitor_.work_width > 0 && test_monitor_.work_height > 0) {
        metrics.work_width = test_monitor_.work_width;
        metrics.work_height = test_monitor_.work_height;
    }
    if (test_monitor_.dpi > 0)
        metrics.scale = test_monitor_.dpi / 96.0;
#endif
    return metrics;
}

// PLUG-102: the colours that say what a status or a problem is, each
// at least 4.5:1 against the window's white, as the words beside them say
// it too: red for a failure (Load failed, a refused file), orange for a
// warning (Mismatch, Silent, Audio fault), blue for a notice, green for
// Active (jrp, 19 December 2026).
constexpr COLORREF failure_colour = RGB(196, 43, 28);
constexpr COLORREF warning_colour = RGB(157, 93, 0);
constexpr COLORREF notice_colour = RGB(0, 95, 184);
constexpr COLORREF positive_colour = RGB(16, 124, 16);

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

// Marks or clears a radio button. Windows takes a cleared one out of the Tab
// order, for a dialog whose arrow keys move between them, and clicks one that
// gets the focus. The window has no dialog loop, so Tab must reach each
// without choosing it (PLUG-125).
void set_radio(HWND button, bool on) {
    SendMessageW(button, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    SetWindowLongW(button, GWL_STYLE, GetWindowLongW(button, GWL_STYLE) | WS_TABSTOP);
    SendMessageW(button, BM_SETDONTCLICK, TRUE, 0);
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

// EDGE-2 step 7: the Response workspace's words as its controls show them
// and the layout measures them.
std::wstring response_more(const ResponseContent& c) {
    std::string more = c.finding.might_mean;
    for (const auto& line : c.finding.more)
        more += (more.empty() ? "" : "\n") + line;
    return crlf(wide(more));
}
std::wstring response_decay(const ResponseContent& c) {
    std::string times;
    for (const auto& line : c.decay_times)
        times += (times.empty() ? "" : "\n") + line;
    return crlf(wide(times));
}
std::wstring legend_title(const LegendEntry& e) {
    return wide(e.note.empty() ? e.label : e.label + " (" + e.note + ")");
}
// The remembered choices, beside the Recent Filters list.
ResponsePreferences remembered_preferences() {
    const auto file = response_preferences_path();
    return file.empty() ? ResponsePreferences{} : read_response_preferences(file);
}

struct Setting {
    ParamID tag = 0;
    std::wstring name, unit, low, middle, high;
    bool list = false;  // Gain mode, Latency: a list whose value is the item's index.
    bool taper = false; // PLUG-52: Gain's trackbar follows gain_position(), in thousandths.
    double minimum = 0, maximum = 1, initial = 0;
    std::vector<std::wstring> choices;
    HWND label = nullptr, control = nullptr, value = nullptr, unit_label = nullptr;
    HWND low_label = nullptr, high_label = nullptr;
    HWND middle_label = nullptr; // EDGE-26: under the tick at Width's middle.
    std::wstring spoken;         // VST3-33: the trackbar's value as screen readers last got it.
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
    // EDGE-2: the user can resize the window where the host lets them.
    tresult PLUGIN_API canResize() override {
        return kResultTrue;
    }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* size) override;
    // VST3-47: a key the host offers the view before its own shortcuts, as
    // REAPER does: kept, and passed to the focused control, when that
    // control uses it (Space on a button, Return and Escape in a setting's
    // box); every other key stays the host's.
    tresult PLUGIN_API onKeyDown(char16 key, int16 code, int16 modifiers) override;
    tresult PLUGIN_API onKeyUp(char16 key, int16 code, int16 modifiers) override;

    OBJ_METHODS(Editor, EditorView)
    DEFINE_INTERFACES
    DEF_INTERFACE(IPlugViewContentScaleSupport)
    END_DEFINE_INTERFACES(EditorView)
    REFCOUNT_METHODS(EditorView)

  private:
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK pane_proc(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK control_proc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    LRESULT handle(UINT, WPARAM, LPARAM);
    LRESULT pane(HWND, UINT, WPARAM, LPARAM);
    void paint_sheet(HWND view, HDC dc);
    void place_sheet(HWND view); // Where the pane `view` is scrolled to.
    bool control_key(HWND control, UINT message, WPARAM key);
    // VST3-47: whether the focused `control` uses the virtual key `key`
    // (host_key()), and whether a message for it already came through
    // onKeyDown() and is not to be acted on twice.
    bool uses_key(HWND control, UINT key) const;
    // A button that drops a menu, which Return opens as Space does.
    bool drops_menu(HWND control) const {
        return control &&
               (control == r_.options || control == problem_example_ || control == c_.with);
    }
    bool host_key_seen(HWND control, UINT message, WPARAM key);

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
    HWND making_ = nullptr; // Where make() puts a control (PLUG-110): the window if none.
    void make_outputs();    // EDGE-20.
    void make_reverb();     // EDGE-14, EDGE-26.
    void make_setting(std::size_t i);
    void value_for_screen_readers(Setting& s, const std::string& text);
    void scale_to(double scale, std::optional<MonitorMetrics> monitor = std::nullopt);
    void make_fonts();
    void delete_fonts();
    COLORREF tone_colour(StatusTone) const;
    void make_tint();
    void make_icon();
    void tooltip(HWND control, UINT message, const wchar_t* text);
    void add_tip(HWND control, const std::wstring& text);
    void set_tip(HWND control, const std::wstring& text);
    void drop_tip(HWND control);
    void show_greyed_tips();
    void close_window();
    void forget_controls();
    int px(double units) const {
        return static_cast<int>(std::lround(units * scale_));
    }
    struct Extent {
        int cx = 0, cy = 0;
    };
    Extent extent(HFONT font, const std::wstring& text) const;
    int line_height() const {
        return extent(body_, L"Xg").cy;
    }
    // The pane a wheel turned over `control` scrolls instead: a list or a
    // slider not in use, which would otherwise change its setting as the
    // pointer passes over it (nullptr: the control takes it).
    HWND wheel_pane(HWND control) const;
    int wrapped_height(HFONT font, const std::wstring& text, int wide) const;
    // PLUG-110 and PLUG-121: lays the window out, in parts (see arrange()).
    int arrange(bool place, bool defer = true);
    struct Measures;
    struct Pass;
    Measures measure_layout();
    void lay(Pass& p, const Measures& m);
    int lay_top_line(Pass& p, const Measures& m);
    int lay_body_top(Pass& p, const Measures& m);
    int lay_response(Pass& p, const Measures& m, int y);
    int lay_speakers(Pass& p, const Measures& m, int y);
    int lay_reverb(Pass& p, const Measures& m, int y);
    int lay_details(Pass& p, const Measures& m, int y);
    int lay_playback(Pass& p, const Measures& m);
    int lay_slider(Pass& p, const Measures& m, const Setting& s, int from, int across, int y,
                   int row_h, bool shown);
    int button_wide(const std::wstring& text) const;
    int quiet_menu_wide(const Setting& s) const;
    int check_wide(const std::wstring& text) const;
    int tallest(HFONT font, const std::vector<std::string>& texts, int at) const;
    void relayout(); // arrange(true), and everything the window paints painted again.
    void repaint();
    // PLUG-110: the panes' scrolling: to `to` pixels from the top of what
    // `view` (a pane) holds, within what it has; and far enough to show
    // `control`.
    void scroll_pane(HWND view, int to);
    void reveal(HWND control);
    // Scrolls the panes that hold `control` until `area` (screen
    // coordinates) is in view: a control's top, or a tall box's caret.
    void reveal_area(HWND control, RECT area);
    // PLUG-119: the first lines of what a disclosure opened.
    void reveal_start(HWND control);
    // PLUG-119: the cues over the workspace's edges, as it is scrolled now.
    void show_cues();
    int cue_height() const;
    bool draw_cue(HWND cue, int wide, int high, bool above);
    // PLUG-119: Latency's menu, drawn without its border.
    bool is_quiet_menu(HWND control) const {
        return control && latency_ != SIZE_MAX && control == settings_[latency_].control &&
               !contrast_;
    }
    void paint_quiet_menu(HWND control, HDC dc) const;
    // A tall read-only box (Technical details): its caret
    // followed as keys move it, and Page Up and Page Down scroll its pane.
    bool tall_box(HWND control) const;
    // The line its caret is on, in screen coordinates, from the line's
    // number and the box's font (a caret far down a tall box gave
    // GetCaretPos a position outside the box): with a selection, its end
    // where `forward` (Shift with Down, Right, End or Page Down), else its
    // start.
    RECT caret_line(HWND box, bool forward) const;
    // Pages the pane that holds `control`, then puts the box's caret on
    // the first line it shows, so the next arrow key goes on from there.
    void page(HWND control, bool down);
    // The window's opening size for the host's getSize(), in pixels.
    void open_at_size(std::optional<MonitorMetrics> monitor = std::nullopt);

    // Reading the report and the settings.
    void refresh();
    WindowContent read_content();
    void show(const WindowContent& c);
    void show_message(const std::optional<TopMessage>& m, bool announce);
    // EDGE-20: Speakers.
    void show_outputs();
    void show_adjust(std::size_t row);
    void show_line();
    void enable(HWND control, bool on);
    void send_output(const OutputEdit& edit);
    void say_refused();
    void forget_refusal();
    void apply_output_box(HWND box);
    bool output_box(HWND control) const {
        return control && (control == o_.name || control == o_.trim || control == o_.delay);
    }
    void ask(const OutputQuestion& question);
    // The system's dialog for either kind of question: whether the answer was
    // yes, and this window still there for it. Held{} must be alive.
    // `no`: what declines, instead of Cancel, and `yes` is then the default.
    // Without `yes` it only says so, with OK.
    bool confirm(const std::string& title, const std::string& text, const std::string& yes,
                 const std::string& no = {});
    // The system's dialog with `buttons`, whose Escape is `declines`: the one
    // pressed, or 0 without an answer for this window. Held{} must be alive.
    int question(const std::string& title, const std::string& text,
                 std::span<const TASKDIALOG_BUTTON> buttons, int preset, bool declines);
    void stop_asking();
    bool output_command(int id, int code, HWND control);
    // EDGE-4: the two filters compared, from the report and, while one is
    // still to be heard, the meters.
    void show_comparison();
    void write_comparison();
    int side_wide(int full) const {
        return (full - px(12)) / 2;
    }
    std::wstring middle_cut(HFONT font, const std::wstring& text, int wide) const;
    void show_description();
    std::wstring description_text() const {
        return wide(comparison_note_.text().empty() ? filter_description(content_)
                                                    : comparison_note_.text());
    }
    void send_comparison(const ComparisonEdit& edit);
    void choose_comparison(const ComparisonItem& item);
    void compare_with_menu();
    bool comparison_command(int id);
    void start_blind();
    void select_workspace(Workspace workspace);
    // EDGE-2: the workspaces the bar, the box at its end and the window's
    // width give now, and the change to them from those shown before.
    ShownWorkspaces shown() const {
        return shown_workspaces(workspace_, preferences_.beside, beside_fits());
    }
    bool beside_fits() const {
        return speakers_fit_beside(workspace_width() / scale_, speakers_least_ / scale_);
    }
    // `clicked`: with the mouse on the bar, which gives the focus back.
    void show_workspaces(bool clicked = false);
    bool speakers_control(HWND control) const;
    int measure_speakers() const;
    void rebuild_audio(const std::vector<convolver::HostFact>& facts);
    void show_meters(); // PLUG-10: Speakers' levels, read at every refresh.
    void show_time(const std::vector<HostReference>&); // EDGE-23.
    bool selecting(HWND box) const;
    void read_settings();
    void read_bypass();
    double plain(ParamID tag);
    int position(const Setting& s, double value) const;
    double value_at(const Setting& s, LRESULT position) const;
    // At the end of the description's line: while Bypass is on, that the
    // speakers' alignment still applies (EDGE-20), else what Auto-Reload
    // watches.
    StepNote line_note() const; // EDGE-19: or where stepping has come to.
    void show_line_note();
    void place_steps_tip();
    void show_steps(); // EDGE-19: Previous and Next, and
    void show_list();  // Details' table of a list's entries.
    void size_list_columns();
    int list_high() const;
    LRESULT draw_list(NMLVCUSTOMDRAW& draw) const;

    // What the user does.
    void command(int id, int code, HWND control);
    void scrolled(HWND control, int code);
    SettingEdits::Host host_edits();
    void reset_setting(std::size_t i);
    bool choose_manual();
    void choose_match_loudness(bool on); // EDGE-14.
    void tick(ParamID tag, bool on);     // A box's setting.
    void apply_typed(std::size_t i);
    bool load(const std::string& path, FileLoad how = FileLoad::chosen);
    // EDGE-19: the next filter in its folder, or the one before; the first
    // or last of `folder` where one is given.
    void step(bool next, const std::string& folder = {});
    // What was chosen or dropped, asked about first where the files leave it
    // open (choose_filter_files()). Held{} must be alive.
    void take(const std::vector<std::string>& paths, FileLoad how);
    void choose_folder();
    void choose_filter(bool beside = false); // EDGE-4: one to compare with.
    // EDGE-20: Save Aligned Copy…, which then asks whether to use it.
    void save_aligned_copy();
    // The paths chosen in a dialog called `title`, which `show` runs, or none.
    std::vector<std::string>
    ask_file(const std::string& title,
             const std::function<win::FileDialog::Chosen(const std::wstring&)>& show);
    void stop_choosing();
    void filter_menu();
    void examples_menu();
    HMENU example_menu(const std::vector<RecentEntry>& examples) const;
    int drop_menu(HMENU menu, HWND button);
    Examples examples_found() const;
    // The problems area's message: the report's, or with none that blocks
    // have run late.
    std::optional<TopMessage> message_now();
    void menu_command(int id);
    void reload();
    void check_files();
    void copy_diagnostics(HWND pressed);
    void show_copied(HWND label, HWND button, bool success);
    void clear_copied(HWND label);
    // DIAG-34: under this instance's tag, so its Copy Diagnostics has it.
    void log(const std::string& line) {
        if (controller)
            owner().log(line);
        else
            host_log("VST3", line);
    }
    void show_log();
    void dropped(HDROP drop);

    HWND hwnd_ = nullptr;
    double scale_ = 1;
    HFONT body_ = nullptr, small_ = nullptr, heading_ = nullptr, strong_ = nullptr;
    int status_slot_ = 0;    // PLUG-116: the widest status_slot_words() word in strong_.
    int speakers_least_ = 0; // EDGE-2: Speakers' least width, its column's beside Response.
    HBRUSH tint_ = nullptr;
    COLORREF tint_colour_ = 0;
    COLORREF grey_ =
        0; // Secondary text: the system's grey text colour when the controls were made.
    HDC measure_ = nullptr;

    // The top line.
    HWND choose_ = nullptr; // PLUG-50: Choose Filter, a split button with the file actions.
    HWND name_ = nullptr, status_ = nullptr, bypass_ = nullptr;
    // EDGE-19: joined, and dimmed with the reason while there is no folder to
    // step through; a dimmed one leaves the mouse to the window, whose own
    // tip there says it.
    HWND previous_ = nullptr, next_ = nullptr;
    RECT steps_box_{};
    std::wstring steps_help_;
    std::string shown_bypass_help_; // DIAG-30: what screen readers last got for Bypass.
    // PLUG-102: the problems area, what it shows (set only when that
    // changes, so a selection in its text and the fix's "Copied" confirmation
    // stay), the fix its button carries out and the symbol drawn beside the
    // headline.
    HWND headline_ = nullptr, message_ = nullptr, problem_fix_ = nullptr;
    HWND problem_fix_copied_ = nullptr; // PLUG-118: "Copied" under the fix's copy button.
    HWND problem_example_ = nullptr;    // PLUG-119: Try an Example, with nothing loaded.
    HWND problem_choose_ = nullptr;     // EDGE-19: Choose File…, beside Step Through Them.
    std::optional<TopMessage> message_shown_;
    WindowAction fix_action_ = WindowAction::none;
    HICON problem_icon_ = nullptr;
    TopKind icon_kind_ = TopKind::notice;
    int icon_size_ = 0;
    HWND copied_ = nullptr; // The copy button whose confirmation label shows for copied_ms.
    HWND description_ = nullptr, watch_note_ = nullptr;
    std::string noted_; // The whole of the watch note.
    // EDGE-4: the filters compared, and what they show (comparison_view.hpp).
    struct ComparisonControls {
        HWND question = nullptr, levels = nullptr, timing = nullptr;
        std::array<HWND, 2> play{}, playing{}, detail{}, keep{};
        HWND start = nullptr;
        std::array<HWND, 4> rounds{}; // During a blind comparison.
        HWND with = nullptr;          // From three filters on.
    };
    ComparisonControls c_;
    ComparisonContent comparison_;
    int question_wide_ = 0; // The room for its question.
    ComparisonNote comparison_note_;
    win::TextDialog name_dialog_;
    RECT playing_box_{}; // The outline of the one that plays, painted.
    StatusPen playing_pen_;
    // The bar: "Show:" and a button for each workspace, in workspaces' order.
    HWND show_label_ = nullptr;
    std::array<HWND, workspaces.size()> workspace_buttons_{};
    HWND beside_ = nullptr;
    Workspace workspace_ = chosen_workspace(); // The one the user chose; showing_, what that gives.
    ShownWorkspaces showing_;
    // Speakers (PLUG-10, EDGE-20): its controls and what they show, from the
    // shared model (outputs_view.hpp).
    struct OutputControls {
        HWND summary = nullptr, clear_peaks = nullptr, input = nullptr;
        HWND never = nullptr, clear_solo = nullptr, reset_all = nullptr;
        HWND list = nullptr;
        HWND heading = nullptr, reset_one = nullptr;
        HWND name_label = nullptr, name = nullptr, polarity_label = nullptr, polarity = nullptr;
        HWND trim_label = nullptr, trim = nullptr, trim_unit = nullptr;
        HWND delay_label = nullptr, delay = nullptr, delay_unit = nullptr, delay_other = nullptr;
        HWND line = nullptr;
    };
    OutputControls o_;
    win::OutputsList outputs_;
    std::optional<OutputsContent> outputs_shown_;
    std::optional<AdjustContent> adjust_;   // None while the filter has no output.
    std::size_t adjust_output_ = 0;         // Whose the Adjust box is.
    std::array<SpeakersTab, 2> tabs_shown_; // Response's button and Speakers'.
    OutputsLine line_shown_;
    HWND outputs_typed_ = nullptr;   // Its box with something typed and not set.
    bool outputs_unwritten_ = false; // Its controls may show what was not set.
    Advice refused_;                 // Why what was last typed was not set.
    bool refusal_kept_ = false;      // Leaving the box said so: the click that did keeps it.
    std::optional<std::size_t> polarity_output_; // Whose Polarity list is open.
    HWND question_ = nullptr;                    // The dialog ask() shows.
    RECT adjust_box_{};                          // Its outline, painted.
    // EDGE-2 step 7: Response, from the shared model (response_view.hpp):
    // its controls, the plot, what the analysis gave and the user chose.
    struct ResponseControls {
        HWND view_label = nullptr, view = nullptr, input_label = nullptr, input = nullptr;
        HWND start = nullptr, whole = nullptr, bands = nullptr, plot = nullptr;
        HWND routing = nullptr, cursor = nullptr, plot_below = nullptr;
        HWND options = nullptr, copied = nullptr, caption = nullptr; // PLUG-111, PLUG-118.
        HWND headline = nullptr, try_line = nullptr, advisory = nullptr;
        HWND more_toggle = nullptr, more = nullptr, decay_toggle = nullptr, decay = nullptr;
        std::vector<HWND> legend;
    };
    ResponseControls r_;
    win::ResponsePlot plot_;
    ResponseAnalysis::Answer answer_; // Holds the response response_source_ points into.
    ResponseSource response_source_;
    ResponseContent response_;
    std::optional<ResponseContent> response_shown_; // What the controls show,
    ResponsePreferences preferences_shown_;         // with these preferences.
    ResponsePreferences preferences_ = remembered_preferences();
    // EDGE-2: the window's width in units of 1/96 inch, from the size the
    // user last gave a window, then from the host.
    double width_ = window_width(preferences_.window_width);
    // PLUG-110 (the stable frame): the window's height in units, as the
    // host last gave it or the window opened at. The window lays itself out
    // for its size and never changes it: only the user or the host does.
    double height_ = opening_height;
    // EDGE-2: the size the user gave this window (the host passed it to
    // checkSizeConstraint() first), in units, remembered when it closes
    // (sized_); a host's or the screen's limit never replaces it.
    double user_width_ = 0, user_height_ = 0;
    bool sized_ = false;
    ViewRect checked_;       // The size checkSizeConstraint() last gave.
    bool attaching_ = false; // attached() may still ask the host for the opening size.
    // PLUG-110: the body under the top line, which scrolls only below the
    // least height, and the workspace in it, which scrolls whenever what it
    // shows is taller than its room; how far each is scrolled, in pixels,
    // and how tall what each holds is. Each pane holds a sheet with its
    // controls, laid out once for what they show: scrolling moves the
    // sheet, as an NSScrollView moves its document, and lays nothing out.
    HWND body_view_ = nullptr, workspace_view_ = nullptr;
    HWND body_sheet_ = nullptr, workspace_sheet_ = nullptr;
    // PLUG-119: the cues over the workspace's top and bottom edges, made when
    // first wanted; plain lines where no child window can be see-through.
    std::array<HWND, 2> cues_{};
    bool plain_cues_ = under_wine();
    // The layout arrange() last gave and what it was laid out for, kept
    // or shared out again as the kind of change since says (PLUG-117,
    // frame_change()); message_count_ changes with each problem shown.
    std::optional<FrameLayout> laid_;
    std::optional<FrameKey> laid_key_;
    std::uint64_t message_count_ = 0;
    int body_scroll_ = 0, workspace_scroll_ = 0, body_hscroll_ = 0;
    int body_content_ = 0, workspace_content_ = 0;
    // Each workspace's place and the control it had focused, kept while
    // another is shown; and whether the bar was last used with the mouse.
    // The last place is for Response with Speakers beside it.
    static constexpr auto unscrolled = [] {
        std::array<int, workspaces.size() + 1> none{};
        none.fill(-1);
        return none;
    }();
    std::array<int, workspaces.size() + 1> scrolled_ = unscrolled; // -1: not shown yet.
    std::array<HWND, workspaces.size() + 1> focused_{};
    bool bar_clicked_ = false;
    // The focus as the mouse went down on the bar, whose button then takes it.
    HWND before_bar_ = nullptr;
    bool restoring_ = false; // select_workspace() gives a control its focus back.
    // The control a mouse button went down on: a click's focus scrolls
    // nothing under the pointer (PLUG-110), only Tab's and the like.
    HWND pressed_ = nullptr;
    // VST3-47: the key onKeyDown() passed to a control, until it is
    // released: the same press arriving as the control's own messages too
    // (a host that offers a key and then sends it anyway) is not acted on
    // twice. `delivering` lets onKeyDown()'s and onKeyUp()'s own through.
    struct HostKey {
        HWND control = nullptr;
        UINT key = 0;
        bool down = false;
    };
    std::optional<HostKey> host_key_;
    bool delivering_ = false;
    // Held while a host is told of an edit to the outputs: it may remove and
    // release the view before it answers.
    struct Held {
        explicit Held(Editor& e) : editor(e) {
            editor.addRef();
        }
        ~Held() {
            editor.release(); // May delete the view: nothing after it.
        }
        Held(const Held&) = delete;
        Held& operator=(const Held&) = delete;
        Editor& editor;
    };
    // Held while onKeyDown() or onKeyUp() passes a key on: a button's click
    // can run a modal loop (Choose Filter's menu, the file dialog) in which
    // the host removes and releases the view.
    struct Delivering {
        explicit Delivering(Editor& e) : editor(e) {
            editor.addRef();
            editor.delivering_ = true;
        }
        ~Delivering() {
            editor.delivering_ = false;
            editor.release(); // May delete the view: nothing after it.
        }
        Delivering(const Delivering&) = delete;
        Delivering& operator=(const Delivering&) = delete;
        Editor& editor;
    };
    // PLUG-110: the least height at `wide` units wide, in pixels, from the
    // controls' sizes, never from what they show (least_height()):
    // measured, nothing moved.
    int least_pixels(double wide);
    // The width the content takes inside the margins, in pixels.
    int full_width() const {
        return px(width_ - 2 * margin);
    }
    // The workspace's: as wide, less what its scroll bar takes from the
    // right margin, so it never changes as the bar comes and goes.
    int workspace_width() const;
    // Response's: less the column Speakers takes beside it.
    int response_width() const {
        return workspace_width() - (shown().beside ? speakers_least_ + px(column_gap) : 0);
    }
    // The output selected, in Response's legend and in Speakers alike.
    std::size_t response_input_ = 0, response_output_ = 0;
    bool more_open_ = false;                             // More about this filter, for this window.
    std::optional<HostMeters> meters_read_;              // For Speakers' line (waiting_note()).
    LateBlocks late_blocks_;                             // From them, for the notice.
    std::vector<std::pair<RECT, LegendEntry>> swatches_; // The legend's, painted.
    ResponseChoices response_choices() const;
    void show_response();
    bool apply_response();
    void make_legend();
    void show_legend();
    void show_routing();
    int routing_column_wide() const;
    void size_routing_columns();
    void system_look_changed();
    void show_cursor_line();
    void response_chosen(bool remember);
    void follow_response();
    bool response_command(int id, int code, HWND control);
    void copy_response_data();
    void plot_options_menu(); // PLUG-111.
    void plot_command(int id);
    // Details.
    HWND title_ = nullptr, audio_heading_ = nullptr;
    // EDGE-19: Rates in this list, and what its table was made from.
    HWND list_heading_ = nullptr, list_ = nullptr, list_line_ = nullptr;
    std::vector<HostListRow> list_shown_;
    HWND reference_toggle_ = nullptr, diagnostics_ = nullptr, diagnostics_copied_ = nullptr;
    HWND log_ = nullptr, reference_ = nullptr;
    // DIAG-50: a hidden box like Technical details', which measures how
    // tall its text is. The edit control breaks lines where DrawText does
    // not (after a hyphen, as in "64-bit" or "x86_64-win"), so DrawText
    // measured long paths a line or two taller than the box shows.
    HWND measure_box_ = nullptr;
    // The last measurement, kept because every layout pass asks again:
    // -1 wide means none (no box yet, or new fonts).
    std::wstring measured_text_;
    int measured_wide_ = -1, measured_height_ = 0;
    int box_text_height(const std::wstring& text, int wide);
    HWND mix_note_ = nullptr;
    // EDGE-14, EDGE-26: Reverb, whose Width is a setting like Mix; EDGE-13:
    // the box at the end of Latency's row and the line over it.
    HWND match_ = nullptr, match_note_ = nullptr, match_advice_ = nullptr, width_note_ = nullptr;
    HWND report_delay_ = nullptr, delay_note_ = nullptr;
    OutputMeterReader meter_reader_;
    // The meters as last read; before the first read (and before the view
    // is attached), what they say before the host starts.
    std::optional<OutputMeterContent> meters_;
    OutputMeterContent meter_content() const {
        return meters_ ? *meters_ : OutputMeterReader().read(std::nullopt);
    }
    // How many outputs Speakers lists, or would before its controls are made.
    std::size_t output_rows() const {
        return outputs_shown_ ? outputs_shown_->rows.size()
                              : outputs_content(content_, meter_content()).rows.size();
    }
    // show() lays the window out once for all it changes.
    bool arrange_held_ = false;
    // EDGE-23: the Processing time lines Technical details show, and the
    // details with them.
    std::vector<HostReference> shown_time_;
    std::wstring details_text() const {
        return reference_text(technical_details(content_.reference, shown_time_));
    }
    std::vector<Setting> settings_;
    std::size_t mix_ = SIZE_MAX;
    std::size_t gain_mode_ = SIZE_MAX; // PLUG-50: in the Gain row (the setting before it).
    std::size_t latency_ = SIZE_MAX;
    std::size_t stereo_width_ = SIZE_MAX; // EDGE-26: in Reverb.
    std::vector<AudioRow> audio_;
    // Owned by the HWND's UI thread from attachment through WM_DESTROY or removal.
    win::ScreenReaders screen_readers_;

    WindowContent content_; // What the window shows.
    std::optional<WindowContent>
        shown_; // What the controls show, so equal content keeps a selection.
    // VST3-48: nothing shown yet since the window opened, so what it shows
    // is not announced. Apart from shown_, which a load clears to show the
    // new report whatever it is, and whose refusal is then announced.
    bool opening_ = true;
    // The report shown_ was made from (PERF-33): an unchanged report is not
    // made into text again.
    std::optional<HostReport> read_;
    std::map<HWND, COLORREF> colours_; // Text colours other than the window's text colour.
    bool contrast_ = false;
    bool reference_shown_ = false;
    bool setting_text_ = false; // The window is writing a box's text, not the user.
    // Where the window paints: the status's dot, the problems area's box
    // and its symbol, the separator above the settings and the one in Reverb.
    RECT dot_{}, box_{}, icon_rect_{};
    StatusPen status_pen_;
    std::vector<int> separators_;
    std::optional<int> reverb_separator_;
    HWND tips_ = nullptr; // The tooltips, made with the controls.

    // PLUG-93: the open edit and the typed box, as the macOS window keeps them.
    SettingEdits edits_{host_edits()};
    ManualGainNote manual_note_; // PLUG-119.
    ChooseRequests choose_requests_;
    win::FileDialog dialog_; // Choose File….
    int modal_ = 0;          // The file dialog or the menu is open (ROBUST-21).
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
        std::wstring path(MAX_PATH, L'\0');
        while (true) {
            const auto size =
                GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
            if (!size) {
                path.clear();
                break;
            }
            if (size < path.size()) {
                path.resize(size);
                break;
            }
            if (path.size() >= 32768) {
                path.clear();
                break;
            }
            path.resize(path.size() * 2);
        }
        context.lpSource = path.empty() ? nullptr : path.c_str();
        s.context = CreateActCtxW(&context);
        WNDCLASSEXW window_class{};
        window_class.cbSize = sizeof window_class;
        window_class.style = CS_HREDRAW | CS_VREDRAW;
        window_class.lpfnWndProc = window_proc;
        window_class.hInstance = module;
        window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        window_class.lpszClassName = win::window_class;
        s.window_class = RegisterClassExW(&window_class);
        // PLUG-110: the body and workspace panes.
        WNDCLASSEXW pane_class{};
        pane_class.cbSize = sizeof pane_class;
        pane_class.lpfnWndProc = pane_proc;
        pane_class.hInstance = module;
        pane_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        pane_class.lpszClassName = win::pane_class;
        RegisterClassExW(&pane_class);
        win::ResponsePlot::register_class(module); // EDGE-2 step 7.
        win::OutputsList::register_class(module);  // EDGE-20.
    }
    {
        Styles styles;
        INITCOMMONCONTROLSEX classes{};
        classes.dwSize = sizeof classes;
        classes.dwICC = ICC_STANDARD_CLASSES | ICC_BAR_CLASSES | ICC_LISTVIEW_CLASSES;
        InitCommonControlsEx(&classes);
    }
    add_setting(gain_id, words::gain, words::gain_unit);
    add_setting(gain_mode_id, words::gain_mode, "");
    add_setting(mix_id, words::mix, words::mix_unit);
    add_setting(latency_id, words::latency, "");
    add_setting(width_id, words::width, words::width_unit);
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        if (settings_[i].tag == gain_id)
            settings_[i].taper = true;
        if (settings_[i].tag == mix_id) {
            mix_ = i;
            settings_[i].low = wide(words::dry); // As reverbs label a wet/dry slider.
            settings_[i].high = wide(words::wet);
        }
        if (settings_[i].tag == width_id) {
            stereo_width_ = i;
            settings_[i].low = wide(words::mono);
            settings_[i].middle = wide(words::as_recorded);
            settings_[i].high = wide(words::wide);
        }
        if (settings_[i].tag == gain_mode_id && i > 0 && !settings_[i - 1].list)
            gain_mode_ = i;
        if (settings_[i].tag == latency_id && settings_[i].list)
            latency_ = i;
    }
    measure_ = CreateCompatibleDC(nullptr);
    // PLUG-124: the size the host asks for before attaching uses the host
    // monitor's own DPI (unless the host overrides via setContentScaleFactor).
    content_ = read_content();
    const auto monitor = opening_monitor(GetDpiForSystem() / 96.0);
    scale_to(monitor.scale, monitor);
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
        UnregisterClassW(win::pane_class, own_module());
        win::ResponsePlot::unregister_class(own_module());
        win::OutputsList::unregister_class(own_module());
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
    hwnd_ =
        CreateWindowExW(WS_EX_CONTROLPARENT | WS_EX_ACCEPTFILES, win::window_class, L"Convolver",
                        WS_CHILD | WS_CLIPCHILDREN | WS_TABSTOP, 0, 0, rect.getWidth(),
                        rect.getHeight(), static_cast<HWND>(parent), nullptr, own_module(), this);
    if (!hwnd_)
        return kResultFalse;
    const tresult result = EditorView::attached(parent, type);
    contrast_ = high_contrast();
    screen_readers_.start(hwnd_);
    create_controls();
    // Read before scale_to() lays it out, so the initial size matches what
    // the window shows now.
    content_ = read_content();
    attaching_ = true;
    scale_to(GetDpiForWindow(hwnd_) / 96.0);
    attaching_ = false;
    shown_.reset();
    opening_ = true;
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
    attaching_ = false;
    close_window();
    EditorView::removed();
    return kResultFalse;
}

tresult PLUGIN_API Editor::removed() try {
    // EDGE-2: the size the user gave this window, for the next one;
    // PLUG-110: never a size a host or the screen limited it to.
    if (sized_) {
        sized_ = false;
        preferences_.window_width = static_cast<int>(std::lround(window_width(user_width_)));
        preferences_.window_height = static_cast<int>(std::lround(user_height_));
        auto remembered = remembered_preferences();
        remembered.window_width = preferences_.window_width;
        remembered.window_height = preferences_.window_height;
        if (const auto file = response_preferences_path(); !file.empty())
            write_response_preferences(file, remembered);
    }
    // A file chosen for this window, a question it asked, or a drag it no
    // longer sees, ends here; what was typed and not set goes too.
    stop_choosing();
    stop_asking();
    outputs_typed_ = nullptr;
    if (controller)
        owner().stop_response(); // EDGE-2: nobody will see it.
    edits_.close();
    // VST3-47: what was typed and not set goes with the window, as on macOS.
    for (std::size_t i = 0; i < settings_.size(); ++i)
        edits_.drop_typing(i);
    close_window();
    return EditorView::removed();
} catch (...) { // ROBUST-21: the window goes all the same.
    close_window();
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
        KillTimer(hwnd_, win::data_copied_timer);
    }
    screen_readers_.stop();
    for (auto& s : settings_)
        s.spoken.clear(); // The next window's trackbars have no value yet.
    shown_bypass_help_.clear();
    audio_.clear();
    colours_.clear();
    separators_.clear();
    reverb_separator_.reset();
    dot_ = {};
    box_ = {};
    icon_rect_ = {};
    reference_shown_ = false;
    shown_.reset();
    opening_ = true;
    host_key_.reset();
    message_shown_.reset();
    fix_action_ = WindowAction::none;
    comparison_ = {};
    comparison_note_ = {};
    c_ = {};
    playing_box_ = {};
    outputs_shown_.reset();
    adjust_.reset();
    tabs_shown_ = {};
    showing_ = {};
    line_shown_ = {};
    refused_ = {};
    refusal_kept_ = false;
    polarity_output_.reset();
    outputs_typed_ = nullptr;
    outputs_unwritten_ = false;
    adjust_box_ = {};
    copied_ = nullptr;
    making_ = nullptr;
    body_view_ = workspace_view_ = nullptr; // Destroyed with the window.
    body_sheet_ = workspace_sheet_ = nullptr;
    cues_ = {};
    laid_.reset();
    laid_key_.reset();
    body_scroll_ = workspace_scroll_ = body_hscroll_ = body_content_ = workspace_content_ = 0;
    scrolled_ = unscrolled;
    focused_ = {};
    before_bar_ = nullptr;
    meters_.reset();
    shown_time_.clear();
    meter_reader_ = {};
    late_blocks_ = {};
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
    choose_ = previous_ = next_ = name_ = status_ = bypass_ = nullptr;
    steps_help_.clear();
    headline_ = message_ = problem_fix_ = problem_fix_copied_ = problem_example_ = nullptr;
    problem_choose_ = nullptr;
    description_ = watch_note_ = show_label_ = nullptr;
    noted_.clear();
    workspace_buttons_ = {};
    beside_ = nullptr;
    outputs_.detach();
    o_ = {};
    title_ = audio_heading_ = nullptr;
    list_heading_ = list_ = list_line_ = nullptr;
    list_shown_.clear();
    reference_toggle_ = diagnostics_ = diagnostics_copied_ = log_ = reference_ = measure_box_ =
        nullptr;
    measured_wide_ = -1;
    mix_note_ = match_ = match_note_ = match_advice_ = width_note_ = nullptr;
    report_delay_ = delay_note_ = nullptr;
    plot_.detach();
    r_ = {};
    response_shown_.reset();
    swatches_.clear();
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        auto& s = settings_[i];
        s.label = s.control = s.value = s.unit_label = nullptr;
        s.low_label = s.middle_label = s.high_label = nullptr;
        edits_.drop_typing(i);
    }
}

tresult PLUGIN_API Editor::setContentScaleFactor(ScaleFactor factor) try {
    if (!(factor > 0) || !std::isfinite(factor)) // ROBUST-21: nor infinite.
        return kInvalidArgument;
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
        if (editor && editor->hwnd_ == window)
            editor->hwnd_ = nullptr;
        return DefWindowProcW(window, message, w, l);
    }
    if (!editor || editor->hwnd_ != window)
        return DefWindowProcW(window, message, w, l);
    return editor->handle(message, w, l);
} catch (...) {
    return DefWindowProcW(window, message, w, l);
}

// PLUG-110: the body and workspace panes and their sheets. What their
// controls send goes to the window's handle(), as if they were the
// window's own; each pane scrolls by moving its sheet (place_sheet()), and
// each sheet paints what lies in it.
LRESULT CALLBACK Editor::pane_proc(HWND window, UINT message, WPARAM w, LPARAM l) try {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(l);
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* editor = reinterpret_cast<Editor*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCDESTROY) {
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        return DefWindowProcW(window, message, w, l);
    }
    if (!editor || !editor->hwnd_ ||
        (window != editor->body_view_ && window != editor->workspace_view_ &&
         window != editor->body_sheet_ && window != editor->workspace_sheet_))
        return DefWindowProcW(window, message, w, l);
    return editor->pane(window, message, w, l);
} catch (...) { // ROBUST-21, as window_proc().
    return DefWindowProcW(window, message, w, l);
}

// Win32 uses the same codes for line, page and thumb movements on both
// axes. Only the vertical panes handle jumps to the ends.
int scroll_target(HWND view, int bar, WPARAM w, int line) {
    SCROLLINFO info{};
    info.cbSize = sizeof info;
    info.fMask = SIF_ALL;
    GetScrollInfo(view, bar, &info);
    switch (LOWORD(w)) {
    case SB_LINEUP:
        return info.nPos - line;
    case SB_LINEDOWN:
        return info.nPos + line;
    case SB_PAGEUP:
        return info.nPos - static_cast<int>(info.nPage);
    case SB_PAGEDOWN:
        return info.nPos + static_cast<int>(info.nPage);
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION:
        return info.nTrackPos;
    case SB_TOP:
        return bar == SB_VERT ? 0 : info.nPos;
    case SB_BOTTOM:
        return bar == SB_VERT ? info.nMax : info.nPos;
    default:
        return info.nPos;
    }
}

LRESULT Editor::pane(HWND view, UINT message, WPARAM w, LPARAM l) {
    const bool sheet = view == body_sheet_ || view == workspace_sheet_;
    switch (message) {
    case WM_HSCROLL:
    case WM_VSCROLL:
        if (l != 0) // A trackbar's, to the sheet that holds it.
            return handle(message, w, l);
        if (sheet)
            return 0;
        if (message == WM_VSCROLL)
            break;
        if (view == body_view_) { // The body's own scroll bar, sideways.
            int to = scroll_target(view, SB_HORZ, w, px(40));
            RECT room;
            GetClientRect(view, &room);
            to = std::clamp(to, 0, std::max(px(width_) - static_cast<int>(room.right), 0));
            if (to != body_hscroll_) {
                body_hscroll_ = to;
                place_sheet(body_view_);
            }
        }
        return 0;
    case WM_ERASEBKGND: {
        RECT all;
        GetClientRect(view, &all);
        FillRect(reinterpret_cast<HDC>(w), &all, GetSysColorBrush(COLOR_WINDOW));
        return 1;
    }
    case WM_LBUTTONDOWN:
        SetFocus(hwnd_); // A click beside the controls ends typing in a box.
        return 0;
    case WM_COMMAND:
    case WM_NOTIFY:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORBTN:
    case WM_DROPFILES:
    case WM_KEYDOWN: // The focus falls here when its control goes (PLUG-125): Tab leaves.
        return handle(message, w, l);
    default:
        break;
    }
    if (sheet) {
        if (message == WM_PAINT) {
            PAINTSTRUCT paint;
            const HDC dc = BeginPaint(view, &paint);
            paint_sheet(view, dc);
            EndPaint(view, &paint);
            return 0;
        }
        // Let the wheel reach the pane that holds the sheet.
        return DefWindowProcW(view, message, w, l);
    }
    switch (message) {
    case WM_VSCROLL:
        scroll_pane(view, scroll_target(view, SB_VERT, w, extent(body_, L"Xg").cy));
        return 0;
    case WM_MOUSEWHEEL: {
        // The workspace when it scrolls, else the body below the least
        // height; otherwise the wheel goes on to the window's parent.
        const int content = view == workspace_view_ ? workspace_content_ : body_content_;
        RECT room;
        GetClientRect(view, &room);
        if (content <= room.bottom)
            break;
        UINT lines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        const int notches = GET_WHEEL_DELTA_WPARAM(w);
        const int step =
            lines == WHEEL_PAGESCROLL ? room.bottom : static_cast<int>(lines) * line_height();
        scroll_pane(view, (view == workspace_view_ ? workspace_scroll_ : body_scroll_) -
                              MulDiv(notches, step, WHEEL_DELTA));
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(view, message, w, l);
}

// What a sheet paints, where it lies in what the sheet holds: in the
// body's, the problems area's box and symbol and the separators under it and
// above the settings; in the workspace's, the legend's swatches, the Adjust
// box's outline and Reverb's separator.
void Editor::paint_sheet(HWND view, HDC dc) {
    const auto old_pen = SelectObject(dc, GetStockObject(DC_PEN));
    const auto old_pen_colour = SetDCPenColor(dc, GetSysColor(COLOR_3DSHADOW));
    if (view == body_sheet_) {
        for (const int y : separators_) {
            MoveToEx(dc, px(margin), y, nullptr);
            LineTo(dc, px(width_ - margin), y);
        }
        // EDGE-4: the outline round the filter that plays, in the accent
        // colour, as wide as on macOS.
        if (!IsRectEmpty(&playing_box_)) {
            const auto old = SelectObject(
                dc, playing_pen_.get(std::max(px(1.5), 1),
                                     GetSysColor(contrast_ ? COLOR_WINDOWTEXT : COLOR_HIGHLIGHT)));
            const auto old_brush = SelectObject(dc, GetSysColorBrush(COLOR_WINDOW));
            const RECT& box = playing_box_;
            RoundRect(dc, box.left + 1, box.top + 1, box.right - 1, box.bottom - 1, px(8), px(8));
            SelectObject(dc, old_brush);
            SelectObject(dc, old);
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
            const RECT& box = box_;
            RoundRect(dc, box.left, box.top, box.right, box.bottom, px(8), px(8));
            SelectObject(dc, old_brush);
            const RECT& symbol = icon_rect_;
            if (problem_icon_ && !IsRectEmpty(&symbol))
                DrawIconEx(dc, symbol.left, symbol.top, problem_icon_, symbol.right - symbol.left,
                           symbol.bottom - symbol.top, 0, nullptr, DI_NORMAL);
        }
    } else {
        for (const auto& [where, entry] : swatches_) // EDGE-2 step 7: the legend's.
            plot_.draw_swatch(dc, where, entry.colour, entry.dash);
        if (!IsRectEmpty(&adjust_box_)) {
            SetDCPenColor(dc,
                          contrast_ ? GetSysColor(COLOR_WINDOWTEXT) : GetSysColor(COLOR_3DSHADOW));
            const auto old_brush = SelectObject(dc, GetSysColorBrush(COLOR_WINDOW));
            const RECT& box = adjust_box_;
            RoundRect(dc, box.left, box.top, box.right, box.bottom, px(8), px(8));
            SelectObject(dc, old_brush);
        }
        if (reverb_separator_) {
            SetDCPenColor(dc, GetSysColor(COLOR_3DSHADOW));
            MoveToEx(dc, px(margin), *reverb_separator_, nullptr);
            LineTo(dc, px(margin) + workspace_width(), *reverb_separator_);
        }
    }
    SelectObject(dc, old_pen);
    SetDCPenColor(dc, old_pen_colour);
}

// The system's colours, high contrast or fonts may have changed.
void Editor::system_look_changed() {
    contrast_ = high_contrast();
    for (HWND& cue : cues_) // Made again in the new colours.
        if (cue)
            DestroyWindow(std::exchange(cue, nullptr));
    const COLORREF grey = GetSysColor(COLOR_GRAYTEXT);
    for (auto& entry : colours_)
        if (entry.second == grey_)
            entry.second = grey;
    grey_ = grey;
    make_tint();
    scale_to(GetDpiForWindow(hwnd_) / 96.0);
    repaint();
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
            if (IsWindowVisible(hwnd_) && !IsIconic(GetAncestor(hwnd_, GA_ROOT))) {
                if (high_contrast() != contrast_) // No message came.
                    system_look_changed();
                refresh();
            }
        } else if (w == win::files_timer) {
            check_files();
        } else if (w == win::data_copied_timer) {
            KillTimer(hwnd_, win::data_copied_timer);
            clear_copied(r_.copied);
        } else if (w == win::copied_timer) {
            KillTimer(hwnd_, win::copied_timer);
            copied_ = nullptr;
            clear_copied(diagnostics_copied_);
            clear_copied(problem_fix_copied_);
        }
        return 0;
    case WM_COMMAND:
        command(LOWORD(w), HIWORD(w), reinterpret_cast<HWND>(l));
        return 0;
    case WM_NOTIFY:
        if (reinterpret_cast<const NMHDR*>(l)->code == BCN_DROPDOWN &&
            reinterpret_cast<const NMHDR*>(l)->hwndFrom == choose_)
            filter_menu(); // May release this view: nothing after it.
        else if (list_ && reinterpret_cast<const NMHDR*>(l)->code == NM_CUSTOMDRAW &&
                 reinterpret_cast<const NMHDR*>(l)->hwndFrom == list_)
            return draw_list(*reinterpret_cast<NMLVCUSTOMDRAW*>(l));
        return 0;
    case WM_HSCROLL:
        scrolled(reinterpret_cast<HWND>(l), LOWORD(w));
        return 0;
    case WM_DROPFILES:
        dropped(reinterpret_cast<HDROP>(w));
        return 0;
#ifdef CONVOLVER_TEST_DPI
    case win::test_dpi:
        scale_to(static_cast<double>(w) / 96.0);
        return 0;
    case win::test_contrast:
        contrast_ = w != 0;
        return 0;
    case win::test_copy_fix: {
        content_ = read_content();
        if (w) {
            content_.tone = StatusTone::warning;
            content_.problem = "Audio fault.";
            content_.plays = "The filter keeps playing.";
            content_.fix = "Copy Diagnostics.";
            content_.action = WindowAction::copy_diagnostics;
        }
        show_message(message_now(), false);
        relayout();
        return 0;
    }
#endif
    case WM_DPICHANGED_AFTERPARENT:
        scale_to(GetDpiForWindow(hwnd_) / 96.0);
        return 0;
    // Windows sends the first two to top-level windows, whose program may
    // not pass them on; the third reaches every window.
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
    case WM_THEMECHANGED:
        system_look_changed();
        return 0;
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
                           (control == headline_ || control == message_ ||
                            control == problem_fix_ || control == problem_fix_copied_ ||
                            control == problem_example_ || control == problem_choose_);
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
        const auto old_pen = SelectObject(dc, GetStockObject(DC_PEN));
        const auto old_pen_colour = GetDCPenColor(dc);
        // Only the dot takes the status colour. The word beside it always
        // uses the window's text colour.
        if (!IsRectEmpty(&dot_)) {
            const COLORREF colour =
                contrast_ ? GetSysColor(COLOR_WINDOWTEXT) : tone_colour(content_.tone);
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
    else if (editor && editor->hwnd_ && editor->host_key_seen(control, message, w))
        return 0;
    else if (editor && editor->hwnd_ && editor->control_key(control, message, w))
        return 0;
    // PLUG-110: a control that takes the focus from the keyboard is
    // scrolled into view, but never one clicked, which would move under
    // the pointer; the bar remembers whether it was clicked or used from
    // the keyboard. In a tall box the caret stays in view as keys move it,
    // and Page Up and Page Down scroll the pane.
    if (editor && editor->hwnd_) {
        switch (message) {
        case WM_KILLFOCUS: // VST3-47: a press passed on ends with the focus.
            if (editor->host_key_ && editor->host_key_->control == control && !editor->delivering_)
                editor->host_key_.reset();
            break;
        case WM_SETFOCUS:
            if (editor->pressed_ != control)
                editor->reveal(control);
            editor->pressed_ = nullptr;
            break;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
            editor->pressed_ = control;
            editor->bar_clicked_ = message == WM_LBUTTONDOWN;
            editor->before_bar_ = std::ranges::find(editor->workspace_buttons_, control) !=
                                          editor->workspace_buttons_.end()
                                      ? GetFocus()
                                      : nullptr;
            break;
        // VST3-47: a host that routes keys as a dialog does (IsDialogMessage,
        // and REAPER) sends a setting's box every key, Return included, as
        // VSTGUI's text boxes ask, and Escape while something is typed in
        // it; a button Space, and Plot options Return too; it keeps the
        // rest. The box moves the focus on Tab itself.
        case WM_GETDLGCODE: {
            LRESULT wants = DefSubclassProc(control, message, w, l);
            const auto* key = reinterpret_cast<const MSG*>(l);
            const UINT pressed = key && key->message == WM_KEYDOWN ? static_cast<UINT>(key->wParam)
                                                                   : static_cast<UINT>(w);
            const bool box = !editor->drops_menu(control) && editor->uses_key(control, VK_RETURN);
            if (editor->uses_key(control, pressed) || (box && pressed != VK_ESCAPE))
                wants |= DLGC_WANTALLKEYS;
            return wants;
        }
        case WM_MOUSEWHEEL:
            if (HWND pane = editor->wheel_pane(control)) {
                SendMessageW(pane, message, w, l);
                return 0;
            }
            break;
        case WM_KEYDOWN:
            editor->pressed_ = nullptr;
            editor->bar_clicked_ = false;
            editor->before_bar_ = nullptr;
            if (editor->tall_box(control)) {
                if (w == VK_PRIOR || w == VK_NEXT) {
                    editor->page(control, w == VK_NEXT);
                    return 0;
                }
                const LRESULT done = DefSubclassProc(control, message, w, l);
                const bool forward = w == VK_DOWN || w == VK_RIGHT || w == VK_END;
                if (GetFocus() == control)
                    editor->reveal_area(control, editor->caret_line(control, forward));
                return done;
            }
            break;
        default:
            break;
        }
        // PLUG-119: Latency's menu paints itself; the messages after which
        // the system would paint it at once are followed by a new painting.
        if (editor->is_quiet_menu(control)) {
            switch (message) {
            case WM_PAINT: {
                PAINTSTRUCT paint;
                editor->paint_quiet_menu(control, BeginPaint(control, &paint));
                EndPaint(control, &paint);
                return 0;
            }
            case WM_PRINTCLIENT:
                editor->paint_quiet_menu(control, reinterpret_cast<HDC>(w));
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_SETFOCUS:
            case WM_KILLFOCUS:
            case WM_ENABLE:
            case WM_KEYDOWN:
            case WM_KEYUP:
            case WM_CHAR:
            case WM_COMMAND: // From its own list.
            case WM_LBUTTONDOWN:
            case WM_LBUTTONUP:
            case WM_MOUSEMOVE:
            case WM_MOUSELEAVE:
            case WM_MOUSEWHEEL:
            case CB_SETCURSEL:
            case CB_SHOWDROPDOWN: {
                const LRESULT done = DefSubclassProc(control, message, w, l);
                InvalidateRect(control, nullptr, FALSE);
                return done;
            }
            default:
                break;
            }
        }
    }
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
    // PLUG-111: Return presses Plot options as Space does, which opens its
    // menu as the key is released; the button itself takes only Space.
    if (drops_menu(control) && key == VK_RETURN && (message == WM_KEYDOWN || message == WM_KEYUP)) {
        SendMessageW(control, message, VK_SPACE,
                     static_cast<LPARAM>(message == WM_KEYDOWN ? 1u : 0xC0000001u));
        return true; // The menu may release this view: nothing after it.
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
    // EDGE-20: the Adjust box's, the same.
    if (output_box(control) && message == WM_KEYDOWN && (key == VK_RETURN || key == VK_ESCAPE)) {
        if (key == VK_RETURN) {
            apply_output_box(control);
        } else {
            outputs_typed_ = nullptr;
            outputs_unwritten_ = true;
            refused_ = {};
            show_outputs();
        }
        if (GetFocus() == control)
            SendMessageW(control, EM_SETSEL, 0, -1);
        return true;
    }
    // A single-line box beeps at these characters; the keys above did it.
    return message == WM_CHAR && (key == L'\t' || key == L'\r' || key == 0x1b);
}

// VST3-47: the Windows key for a key a host offers (IPlugView::onKeyDown)
// that a control of the window can use, or 0. REAPER gives Space as a
// virtual key code, and may give the character alone.
UINT host_key(char16 key, int16 code, int16 modifiers) {
    // A shortcut with Ctrl or Alt stays the host's.
    if (modifiers & (kCommandKey | kAlternateKey | kControlKey))
        return 0;
    if (code == KEY_SPACE || (code == 0 && key == u' '))
        return VK_SPACE;
    if (code == KEY_RETURN || code == KEY_ENTER || (code == 0 && key == u'\r'))
        return VK_RETURN;
    if (code == KEY_ESCAPE || (code == 0 && key == 0x1b))
        return VK_ESCAPE;
    return 0;
}

// REAPER (7.86) offers a key to the view first and uses it as its own
// shortcut unless the view keeps it: Space starts playback, and Escape
// closes the window, whose focus leaving a box then sets what was typed in
// it. A key the focused control uses is kept and passed to it, as if the
// host had sent it; any other stays the host's. Its release (onKeyUp())
// finishes the press, which is when a button acts. Escape in a box with
// nothing typed in it stays the host's, so a second Escape closes REAPER's
// window.
tresult PLUGIN_API Editor::onKeyDown(char16 key, int16 code, int16 modifiers) try {
    const UINT k = host_key(key, code, modifiers);
    const HWND focus = GetFocus();
    if (!k || !hwnd_ || !focus || !IsChild(hwnd_, focus) || !uses_key(focus, k))
        return kResultFalse;
    host_key_ = HostKey{focus, k, true};
    {
        const Delivering held(*this);
        SendMessageW(focus, WM_KEYDOWN, k, 1);
    } // May release this view: nothing after it.
    return kResultTrue;
} catch (...) { // ROBUST-21: the key stays the host's.
    return kResultFalse;
}

tresult PLUGIN_API Editor::onKeyUp(char16 key, int16 code, int16 modifiers) try {
    const UINT k = host_key(key, code, modifiers);
    if (!k || !host_key_ || host_key_->key != k)
        return kResultFalse;
    const HostKey kept = *host_key_;
    host_key_.reset();
    if (kept.down && hwnd_ && IsWindow(kept.control)) {
        // A button's click: Choose Filter or the fix may run a modal loop.
        const Delivering held(*this);
        SendMessageW(kept.control, WM_KEYUP, k, static_cast<LPARAM>(0xC0000001u));
    } // May release this view: nothing after it.
    return kResultTrue;
} catch (...) { // ROBUST-21, as onKeyDown().
    return kResultFalse;
}

bool Editor::uses_key(HWND control, UINT key) const {
    if (key == VK_SPACE) { // A button, a check box or a radio button.
        wchar_t type[16]{};
        GetClassNameW(control, type, static_cast<int>(std::size(type)));
        return CompareStringOrdinal(type, -1, WC_BUTTONW, -1, TRUE) == CSTR_EQUAL;
    }
    if (key != VK_RETURN && key != VK_ESCAPE)
        return false;
    if (drops_menu(control)) // PLUG-111: Return opens its menu, as Space does.
        return key == VK_RETURN;
    for (std::size_t i = 0; i < settings_.size(); ++i)
        if (!settings_[i].list && settings_[i].value == control)
            return key == VK_RETURN || edits_.typed(i);
    if (output_box(control)) // EDGE-20.
        return key == VK_RETURN || outputs_typed_ == control;
    return false;
}

// The control's own messages for a press onKeyDown() already passed to it
// are dropped (the key, and the character it makes); its release ends the
// press.
bool Editor::host_key_seen(HWND control, UINT message, WPARAM key) {
    if (delivering_ || !host_key_ || host_key_->control != control || host_key_->key != key)
        return false;
    if (message == WM_KEYUP) {
        host_key_->down = false;
        return false;
    }
    return host_key_->down && (message == WM_KEYDOWN || message == WM_CHAR);
}

HWND Editor::make(const wchar_t* type, const std::wstring& text, DWORD style, int id,
                  DWORD extended) {
    HWND control = CreateWindowExW(
        extended, type, text.c_str(), WS_CHILD | style, 0, 0, 0, 0, making_ ? making_ : hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), own_module(), nullptr);
    if (control)
        SetWindowSubclass(control, control_proc, 1, reinterpret_cast<DWORD_PTR>(this));
    return control;
}

// VST3-33: the value Narrator and NVDA read for the Gain or Mix trackbar, its
// setting with the unit ("-6 dB", "50% wet"), not the trackbar's position,
// which for Gain is not even in decibels (PLUG-52's taper). Set whenever the
// value changes, from the keyboard, a drag, the box or the host's
// automation (ScreenReaders::value()).
void Editor::value_for_screen_readers(Setting& s, const std::string& text) {
    if (!s.control)
        return;
    const std::wstring spoken = wide(text);
    if (spoken != s.spoken && screen_readers_.value(s.control, spoken))
        s.spoken = spoken;
}

void Editor::create_controls() {
    Styles styles;
    grey_ = GetSysColor(COLOR_GRAYTEXT);
    const DWORD label = SS_LEFT | SS_NOPREFIX;
    const DWORD shown = WS_VISIBLE;
    // Tab reaches the problem controls before the workspace bar, even
    // though lay_body_top() places the problem below the bar.
    // The top line: Choose Filter (PLUG-50, holding every file action), the
    // filter's file name (a long one loses its middle, so the extension
    // stays, and its tooltip has all of it), the status as a dot and a
    // word, and Bypass at the end. SS_NOTIFY: a static control has a
    // tooltip only if it takes the mouse.
    choose_ = make(L"BUTTON", wide(words::choose_filter), shown | WS_TABSTOP | BS_SPLITBUTTON,
                   win::choose);
    screen_readers_.name(choose_, wide(words::choose_filter));
    previous_ = make(L"BUTTON", L"\u2039", shown | WS_TABSTOP | BS_PUSHBUTTON, win::previous_step);
    next_ = make(L"BUTTON", L"\u203A", shown | WS_TABSTOP | BS_PUSHBUTTON, win::next_step);
    screen_readers_.name(previous_, wide(words::previous_filter));
    screen_readers_.name(next_, wide(words::next_filter));
    name_ = make(L"STATIC", L"", shown | label | SS_PATHELLIPSIS | SS_NOTIFY, win::filter_name);
    status_ = make(L"STATIC", L"", shown | SS_LEFT | SS_NOPREFIX | SS_NOTIFY, win::status);
    bypass_ =
        make(L"BUTTON", wide(words::bypass), shown | WS_TABSTOP | BS_AUTOCHECKBOX, win::bypass);
    // PLUG-110: everything under the top line is in the body, and the
    // workspaces in the workspace pane in it, after the bar in Tab order.
    const auto make_pane = [&](HWND parent, int id) {
        return CreateWindowExW(WS_EX_CONTROLPARENT | WS_EX_ACCEPTFILES, win::pane_class, L"",
                               WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 0, 0, parent,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), own_module(),
                               this);
    };
    body_view_ = make_pane(hwnd_, win::body_pane);
    body_sheet_ = body_view_ ? make_pane(body_view_, win::body_sheet) : nullptr;
    if (!body_sheet_)
        throw std::bad_alloc(); // attached() closes the window.
    making_ = body_sheet_;
    // The problems area: the headline, then read-only text the user can
    // select and copy (what plays and why, Cause and Fix, the note), which
    // scrolls past what the window gives it (frame_layout()), and the
    // button that carries out the fix,
    // drawn as the default button without being one (Return still goes to
    // the host). Hidden with nothing to say.
    headline_ = make(L"STATIC", L"", label, win::problem_headline);
    message_ =
        make(L"EDIT", L"", WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, win::message);
    screen_readers_.name(message_, wide(words::status_details));
    problem_fix_ = make(L"BUTTON", L"", WS_TABSTOP | BS_DEFPUSHBUTTON, win::problem_fix);
    problem_fix_copied_ = make(L"STATIC", L"", SS_RIGHT | SS_NOPREFIX, win::problem_fix_copied);
    colours_[problem_fix_copied_] = grey_;
    problem_example_ =
        make(L"BUTTON", example_title, WS_TABSTOP | BS_PUSHBUTTON, win::problem_example);
    screen_readers_.menu_button(problem_example_, wide(words::try_an_example));
    problem_choose_ =
        make(L"BUTTON", wide(words::choose_file), WS_TABSTOP | BS_PUSHBUTTON, win::problem_choose);
    // EDGE-4: the filters compared, over the filter described.
    c_.question = make(L"STATIC", L"", label, win::compare_question);
    c_.levels = make(L"BUTTON", L"Match levels", WS_TABSTOP | BS_AUTOCHECKBOX, win::match_levels);
    screen_readers_.describe(c_.levels, wide(match_levels_help()));
    c_.timing = make(L"BUTTON", L"Match timing", WS_TABSTOP | BS_AUTOCHECKBOX, win::match_timing);
    c_.start = make(L"BUTTON", L"", WS_TABSTOP | BS_PUSHBUTTON, win::compare_blind_start);
    for (int i = 0; i < 2; ++i) {
        const auto side = static_cast<std::size_t>(i);
        c_.play[side] =
            make(L"BUTTON", L"", WS_TABSTOP | BS_PUSHBUTTON, win::compare_play_first + i);
        c_.playing[side] = make(L"STATIC", L"", SS_CENTER | SS_NOPREFIX | SS_NOTIFY,
                                win::compare_playing_first + i);
        c_.detail[side] =
            make(L"STATIC", L"", label | SS_ENDELLIPSIS | SS_NOTIFY, win::compare_detail_first + i);
        colours_[c_.detail[side]] = grey_;
        c_.keep[side] =
            make(L"BUTTON", L"", WS_TABSTOP | BS_PUSHBUTTON, win::compare_keep_first + i);
    }
    for (std::size_t i = 0; i < c_.rounds.size(); ++i)
        c_.rounds[i] = make(L"BUTTON", L"", WS_TABSTOP | BS_PUSHBUTTON,
                            win::compare_blind_first + static_cast<int>(i));
    c_.with = make(L"BUTTON", (wide(compare_with_title) + L" \u25BC").c_str(),
                   WS_TABSTOP | BS_PUSHBUTTON, win::compare_with);
    screen_readers_.menu_button(c_.with, wide(compare_with_title));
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
    beside_ = make(L"BUTTON", wide(beside_title(true)), WS_TABSTOP | BS_AUTOCHECKBOX,
                   win::speakers_beside);
    SendMessageW(beside_, BM_SETCHECK, preferences_.beside ? BST_CHECKED : BST_UNCHECKED, 0);
    screen_readers_.describe(beside_, wide(beside_help));
    workspace_view_ = make_pane(body_sheet_, win::workspace_pane);
    workspace_sheet_ = workspace_view_ ? make_pane(workspace_view_, win::workspace_sheet) : nullptr;
    if (!workspace_sheet_) {
        making_ = nullptr;
        throw std::bad_alloc();
    }
    making_ = workspace_sheet_;
    // EDGE-2 step 7, PLUG-119: Response (response_view.hpp), in reading
    // order: View, Input, Scale, Show Bands and Plot options; the plot (a
    // focusable chart) or the Routing table; the cursor's line; the caption;
    // the finding; More about this filter and Decay times by band. The
    // legend's radio buttons are made as the legend changes (make_legend()),
    // and come before the plot in Tab order.
    const DWORD list = WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST;
    r_.view_label = make(L"STATIC", wide(words::view), label, win::response_view_label);
    r_.view = make(WC_COMBOBOXW, L"", list, win::response_view);
    for (const auto v : response_views)
        SendMessageW(r_.view, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(wide(response_view_name(v)).c_str()));
    screen_readers_.name(r_.view, L"View");
    r_.input_label = make(L"STATIC", wide(words::input), label, win::response_input_label);
    r_.input = make(WC_COMBOBOXW, L"", list, win::response_input);
    screen_readers_.name(r_.input, L"Input");
    // Start and Whole are the impulse's scale, as one group on the Mac. Not
    // BS_AUTORADIOBUTTON, which clears the legend's buttons too (PLUG-125).
    r_.start = make(L"BUTTON", wide(words::start), WS_TABSTOP | BS_RADIOBUTTON | BS_PUSHLIKE,
                    win::response_start);
    r_.whole = make(L"BUTTON", wide(words::whole), WS_TABSTOP | BS_RADIOBUTTON | BS_PUSHLIKE,
                    win::response_whole);
    screen_readers_.name(r_.start, wide(std::string(words::scale) + " " + words::start));
    screen_readers_.name(r_.whole, wide(std::string(words::scale) + " " + words::whole));
    r_.bands =
        make(L"BUTTON", wide(words::show_bands), WS_TABSTOP | BS_AUTOCHECKBOX, win::response_bands);
    // PLUG-111, PLUG-118: a button that drops Plot options' menu below it; the
    // arrow says so, its title and accessible name stay Plot options, and Copy
    // Data's answer shows near it.
    r_.copied = make(L"STATIC", L"", SS_RIGHT | SS_NOPREFIX, win::response_copied);
    colours_[r_.copied] = grey_;
    r_.options = make(L"BUTTON", options_title, WS_TABSTOP | BS_PUSHBUTTON, win::response_options);
    screen_readers_.menu_button(r_.options, wide(words::plot_options));
    r_.plot_below = make(L"STATIC", L"", label, win::response_plot_below);
    colours_[r_.plot_below] = grey_;
    r_.plot = make(win::plot_class, L"", WS_TABSTOP, win::response_plot);
    plot_.attach(r_.plot, {[this](std::size_t output) {
                               response_output_ = output;
                               response_chosen(false);
                           },
                           [this] { show_cursor_line(); }});
    screen_readers_.role(r_.plot, 0x11); // ROLE_SYSTEM_CHART (oleacc.h).
    r_.routing = make(WC_LISTVIEWW, L"",
                      WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_NOSORTHEADER | LVS_SINGLESEL,
                      win::response_routing);
    if (r_.routing)
        SendMessageW(r_.routing, LVM_SETEXTENDEDLISTVIEWSTYLE, 0,
                     LVS_EX_GRIDLINES | LVS_EX_LABELTIP | LVS_EX_INFOTIP);
    screen_readers_.name(r_.routing, L"Routing");
    r_.cursor = make(L"STATIC", L"", label | SS_ENDELLIPSIS | SS_NOTIFY, win::response_cursor);
    screen_readers_.name(r_.cursor, L"Cursor");
    r_.caption = make(L"STATIC", L"", label | SS_NOTIFY, win::response_caption);
    colours_[r_.caption] = grey_;
    r_.headline = make(L"STATIC", L"", label | SS_NOTIFY, win::response_headline);
    r_.try_line = make(L"STATIC", L"", label | SS_NOTIFY, win::response_try);
    r_.advisory = make(L"STATIC", L"", label | SS_NOTIFY, win::response_advisory);
    colours_[r_.advisory] = warning_colour;
    r_.more_toggle = make(L"BUTTON", wide(words::more_about_filter), WS_TABSTOP | BS_AUTOCHECKBOX,
                          win::response_more_toggle);
    r_.more = make(L"STATIC", L"", label | SS_NOTIFY, win::response_more);
    r_.decay_toggle = make(L"BUTTON", wide(words::decay_times_by_band),
                           WS_TABSTOP | BS_AUTOCHECKBOX, win::response_decay_toggle);
    r_.decay = make(L"STATIC", L"", label | SS_NOTIFY, win::response_decay);

    make_outputs();
    make_reverb();
    // Details: which instance this is, Host and signal (rebuild_audio()
    // makes its rows), and the file, software and log lines, folded away,
    // with Copy Diagnostics and Show Log on their row.
    title_ = make(L"STATIC", L"", label | SS_ENDELLIPSIS, win::title);
    colours_[title_] = grey_;
    list_heading_ = make(L"STATIC", wide(words::rates_in_list), label, win::list_heading);
    list_ = make(WC_LISTVIEWW, L"",
                 WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_NOSORTHEADER | LVS_SINGLESEL,
                 win::list_table);
    if (list_)
        SendMessageW(list_, LVM_SETEXTENDEDLISTVIEWSTYLE, 0,
                     LVS_EX_FULLROWSELECT | LVS_EX_LABELTIP | LVS_EX_DOUBLEBUFFER);
    screen_readers_.name(list_, wide(words::rates_in_list));
    list_line_ = make(L"STATIC", L"", label, win::list_line);
    colours_[list_line_] = grey_;
    audio_heading_ = make(L"STATIC", wide(words::host_and_signal), label, win::audio_heading);
    reference_toggle_ = make(L"BUTTON", L"Show technical details", WS_TABSTOP | BS_AUTOCHECKBOX,
                             win::reference_toggle);
    diagnostics_copied_ = make(L"STATIC", L"", SS_RIGHT | SS_NOPREFIX, win::diagnostics_copied);
    colours_[diagnostics_copied_] = grey_;
    diagnostics_ = make(L"BUTTON", wide(words::copy_diagnostics), WS_TABSTOP | BS_PUSHBUTTON,
                        win::diagnostics);
    log_ = make(L"BUTTON", L"Show Log in Explorer", WS_TABSTOP | BS_PUSHBUTTON, win::log);
    // PLUG-110: whole, as the workspace scrolls.
    reference_ = make(L"EDIT", L"", WS_TABSTOP | ES_MULTILINE | ES_READONLY, win::reference);
    screen_readers_.name(reference_, wide(words::technical_details));
    measure_box_ = make(L"EDIT", L"", ES_MULTILINE | ES_READONLY, 0);
    making_ = body_sheet_;
    // The settings, each a row of the form; Gain mode's list first in Tab
    // order, since it leads the Gain row.
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < settings_.size(); ++i)
        order.push_back(i);
    if (gain_mode_ != SIZE_MAX)
        std::swap(order[gain_mode_ - 1], order[gain_mode_]);
    for (const std::size_t i : order)
        if (i != stereo_width_) // Reverb's.
            make_setting(i);
    if (mix_ != SIZE_MAX) {
        mix_note_ = make(L"STATIC", L"", shown | label, win::mix_note);
        colours_[mix_note_] = grey_;
    }
    if (parameter(report_filter_delay_id)) {
        delay_note_ = make(L"STATIC", L"", shown | label, win::filter_delay_note);
        colours_[delay_note_] = grey_;
        report_delay_ = make(L"BUTTON", wide(words::report_filter_delay),
                             shown | WS_TABSTOP | BS_AUTOCHECKBOX, win::report_filter_delay);
        screen_readers_.describe(report_delay_, wide(report_filter_delay_help));
    }
    making_ = nullptr;
    showing_ = this->shown();
    for (std::size_t i = 0; i < workspaces.size(); ++i)
        set_radio(workspace_buttons_[i], workspaces[i] == showing_.workspace);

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
    for (const auto& [control, help] : {std::pair{o_.clear_peaks, clear_peaks_help},
                                        {o_.never, never_unfiltered_help},
                                        {o_.clear_solo, clear_solo_help},
                                        {o_.reset_all, reset_all_help},
                                        {o_.reset_one, reset_alignment_help},
                                        {o_.name, name_help},
                                        {o_.trim, trim_help},
                                        {o_.delay, delay_help},
                                        {o_.polarity, polarity_help}})
        add_tip(control, wide(help));
    add_tip(log_, wide(log_help("File Explorer")));
    add_tip(match_, wide(match_loudness_help));
    add_tip(report_delay_, wide(report_filter_delay_help));
    for (const auto& s : settings_) {
        if (s.list) { // PLUG-65: Gain mode's and Latency's, shared with macOS.
            add_tip(s.control, wide(choice_help(utf8(s.name))));
            continue;
        }
        // PLUG-52: what Gain and Mix do, the Ctrl-click reset, and the box.
        add_tip(s.control, wide(slider_help(utf8(s.name), "Ctrl-click")));
        add_tip(s.value, wide(value_box_help));
    }
    // Set with what they show (show(), show_outputs()): the status word's
    // tip, the name's, the description's (the taps), the watch note's, the
    // levels', the line's under the Adjust box and the Speakers button's
    // while it carries a mark; a tip with no text does not appear.
    for (HWND control : {status_, name_, description_, watch_note_, o_.summary, o_.input, o_.line})
        add_tip(control, L"");
    add_tip(beside_, wide(beside_help));
    for (HWND button : workspace_buttons_)
        add_tip(button, L"");
    add_tip(c_.levels, wide(match_levels_help()));
    add_tip(c_.timing, L"");
    for (std::size_t i = 0; i < 2; ++i)
        for (HWND control : {c_.play[i], c_.playing[i], c_.detail[i], c_.keep[i]})
            add_tip(control, L"");
    add_tip(c_.start, L"");
    for (HWND control : c_.rounds)
        add_tip(control, L"");
    add_tip(c_.with, L"");
    // EDGE-2 step 7: Response's, as on macOS.
    add_tip(r_.view, L"What the plot shows: the impulse, the frequency response, the phase, "
                     L"the decay or the routing.");
    add_tip(r_.start, L"The waveform from 5 ms before the first arrival to 50 ms after it.");
    add_tip(r_.whole, L"The whole response's envelope, in dB below its peak.");
    add_tip(r_.bands, L"Draws the selected speaker's decay in octave bands from 125 Hz to 8 kHz, "
                      L"each labelled with its decay time.");
    add_tip(r_.plot, wide(plot_help));
    add_tip(r_.options, wide(plot_options_help));
    add_tip(problem_example_, wide(example_help));
    for (HWND control : {previous_, next_, problem_fix_})
        add_tip(control, L"");
    if (tips_) { // The window's own, over Previous and Next, for while they are dimmed.
        TOOLINFOW info{};
        info.cbSize = sizeof info;
        info.uFlags = TTF_SUBCLASS;
        info.hwnd = hwnd_;
        info.uId = win::previous_step;
        info.lpszText = const_cast<wchar_t*>(L"");
        SendMessageW(tips_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
    }
    for (HWND control : {r_.cursor, r_.caption, r_.headline, r_.try_line, r_.more, r_.decay})
        add_tip(control, L"");
}

// A setting's row: its label, its slider or list, and its box or note. In the
// order made, which is Tab's.
void Editor::make_setting(std::size_t i) {
    const DWORD label = SS_LEFT | SS_NOPREFIX;
    // A workspace's are shown with it (arrange()).
    const DWORD shown = i == stereo_width_ ? 0 : WS_VISIBLE;
    Setting& s = settings_[i];
    const int id = win::settings + win::setting_stride * static_cast<int>(i);
    s.label = make(L"STATIC", s.name + L":",
                   (i == gain_mode_ ? 0 : shown) | SS_NOPREFIX |
                       (i == stereo_width_ ? SS_LEFT : SS_RIGHT),
                   id + win::label);
    if (s.list) {
        s.control = make(WC_COMBOBOXW, L"", shown | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                         id + win::control);
        for (const auto& item : s.choices)
            SendMessageW(s.control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
        // Latency's time; the note under the Gain row comes after
        // Gain's controls (below), in reading order.
        if (i != gain_mode_) {
            s.value = make(L"STATIC", L"", shown | label, id + win::value);
            colours_[s.value] = colours_[s.label] = grey_;
        }
    } else {
        s.control =
            make(TRACKBAR_CLASSW, L"",
                 shown | WS_TABSTOP | TBS_HORZ | (s.middle.empty() ? TBS_NOTICKS : TBS_BOTTOM),
                 id + win::control);
        const int steps = position(s, s.maximum);
        SendMessageW(s.control, TBM_SETRANGEMIN, FALSE, 0);
        SendMessageW(s.control, TBM_SETRANGEMAX, FALSE, steps);
        if (!s.middle.empty()) // Windows marks the ends itself.
            SendMessageW(s.control, TBM_SETTIC, 0, steps / 2);
        // Mix: 1% and 10%. Gain: 1% and 10% of its travel (PLUG-52).
        SendMessageW(s.control, TBM_SETLINESIZE, 0, 10);
        SendMessageW(s.control, TBM_SETPAGESIZE, 0, 100);
        s.value = make(L"EDIT", L"", shown | WS_TABSTOP | WS_BORDER | ES_RIGHT | ES_AUTOHSCROLL,
                       id + win::value);
        // DIAG-30: not the trackbar's name alone, and with the unit
        // the box leaves to the label after it ("Gain (dB)").
        screen_readers_.name(s.value,
                             s.unit.empty() ? s.name : s.name + L" (" + trimmed(s.unit) + L")");
        s.unit_label = make(L"STATIC", s.unit, shown | label, id + win::unit);
        colours_[s.unit_label] = grey_;
        if (!s.low.empty()) {
            s.low_label = make(L"STATIC", s.low, shown | label, id + win::low);
            if (!s.middle.empty()) {
                s.middle_label =
                    make(L"STATIC", s.middle, shown | SS_CENTER | SS_NOPREFIX, id + win::middle);
                colours_[s.middle_label] = grey_;
            }
            s.high_label = make(L"STATIC", s.high, shown | SS_RIGHT | SS_NOPREFIX, id + win::high);
            colours_[s.low_label] = colours_[s.high_label] = grey_;
        }
    }
    // VST3-33: a trackbar is a slider with its setting as its value for
    // Narrator, which reads UI Automation; a list is named.
    if (s.list)
        screen_readers_.name(s.control, s.name);
    else
        screen_readers_.slider(s.control, s.name);
    if (i + 1 == gain_mode_) { // The note under the Gain row, after the row.
        Setting& m = settings_[gain_mode_];
        m.value =
            make(L"STATIC", L"", shown | label,
                 win::settings + win::setting_stride * static_cast<int>(gain_mode_) + win::value);
        colours_[m.value] = grey_;
    }
}

// Reverb: Match loudness with what it does to the filter that plays, then
// Width.
void Editor::make_reverb() {
    const DWORD label = SS_LEFT | SS_NOPREFIX;
    if (parameter(match_loudness_id)) {
        match_ = make(L"BUTTON", wide(words::match_loudness), WS_TABSTOP | BS_AUTOCHECKBOX,
                      win::match_loudness);
        screen_readers_.describe(match_, wide(match_loudness_help));
        match_note_ = make(L"STATIC", L"", label, win::match_note);
        match_advice_ = make(L"STATIC", L"", label, win::match_advice);
        colours_[match_advice_] = grey_;
    }
    if (stereo_width_ == SIZE_MAX)
        return;
    make_setting(stereo_width_);
    width_note_ = make(L"STATIC", L"", label, win::width_note);
    colours_[width_note_] = grey_;
}

// Speakers (PLUG-10, EDGE-20), in reading order: the summary with Clear
// Peaks at its end and the input's peak under it; the box for unfiltered sound,
// Clear Solo and Reset All Alignment…, always in their places; the list of
// outputs, which scrolls; the Adjust box; and the line under it.
void Editor::make_outputs() {
    const DWORD label = SS_LEFT | SS_NOPREFIX, button = WS_TABSTOP | BS_PUSHBUTTON;
    const DWORD box = WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL;
    o_.summary = make(L"STATIC", L"", label | SS_ENDELLIPSIS | SS_NOTIFY, win::output_summary);
    o_.clear_peaks = make(L"BUTTON", wide(words::clear_peaks), button, win::clear_peaks);
    o_.input = make(L"STATIC", L"", label | SS_ENDELLIPSIS | SS_NOTIFY, win::output_input);
    o_.never = make(L"BUTTON", wide(words::never_unfiltered), WS_TABSTOP | BS_AUTOCHECKBOX,
                    win::never_unfiltered);
    screen_readers_.describe(o_.never, wide(never_unfiltered_help));
    o_.clear_solo = make(L"BUTTON", wide(words::clear_solo), button | WS_DISABLED, win::clear_solo);
    o_.reset_all =
        make(L"BUTTON", wide(words::reset_all_alignment), button | WS_DISABLED, win::reset_all);
    o_.list = CreateWindowExW(
        WS_EX_CONTROLPARENT, win::outputs_class, L"",
        WS_CHILD | WS_BORDER | WS_CLIPCHILDREN | WS_VSCROLL, 0, 0, 0, 0, workspace_sheet_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(win::outputs_list)), own_module(), nullptr);
    screen_readers_.name(o_.list, wide(words::speakers));
    outputs_.attach(o_.list,
                    {.make =
                         [this](HWND list, const std::wstring& title, DWORD style, int id) {
                             Styles styles;
                             const HWND was = std::exchange(making_, list);
                             HWND made = make(L"BUTTON", title, style, id);
                             making_ = was;
                             if (!made)
                                 throw std::bad_alloc();
                             add_tip(made, L"");
                             return made;
                         },
                     .closing = [this](HWND made) { drop_tip(made); },
                     .describe =
                         [this](HWND made, const std::wstring& name, const std::wstring& more) {
                             screen_readers_.name(made, name);
                             screen_readers_.describe(made, more);
                             set_tip(made, more);
                         },
                     .select =
                         [this](std::size_t output) {
                             response_output_ = output;
                             response_input_ =
                                 input_reaching(response_source_, response_input_, output);
                             if (adjust_output_ == output)
                                 forget_refusal();
                             show_outputs();
                             if (shown().beside)
                                 response_chosen(false);
                         },
                     .mute =
                         [this](std::size_t output, bool on) {
                             OutputEdit edit;
                             edit.kind = OutputEdit::Kind::mute;
                             edit.output = output;
                             edit.on = on;
                             send_output(edit);
                         },
                     .solo =
                         [this](std::size_t output, bool on) {
                             OutputEdit edit;
                             edit.kind = OutputEdit::Kind::solo;
                             edit.output = output;
                             edit.on = on;
                             send_output(edit);
                         }});
    const auto titled = [](const char* text) { return wide(text) + L":"; };
    o_.heading = make(L"STATIC", L"", label | SS_ENDELLIPSIS, win::adjust_heading);
    o_.reset_one =
        make(L"BUTTON", wide(words::reset_alignment), button | WS_DISABLED, win::reset_one);
    o_.name_label = make(L"STATIC", titled(words::name), label, win::adjust_name_label);
    o_.name = make(L"EDIT", L"", box, win::adjust_name);
    SendMessageW(o_.name, EM_SETLIMITTEXT, max_output_name_bytes, 0);
    o_.polarity_label = make(L"STATIC", titled(words::polarity), label, win::adjust_polarity_label);
    const auto list = [&](int id, std::initializer_list<const char*> items) {
        HWND made = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, id);
        for (const char* item : items)
            SendMessageW(made, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(item).c_str()));
        return made;
    };
    o_.polarity = list(win::adjust_polarity, {words::normal, words::inverted});
    o_.trim_label = make(L"STATIC", titled(words::trim), label, win::adjust_trim_label);
    o_.trim = make(L"EDIT", L"", box | ES_RIGHT, win::adjust_trim);
    o_.trim_unit = make(L"STATIC", L"dB", label, win::adjust_trim_unit);
    o_.delay_label = make(L"STATIC", titled(words::delay), label, win::adjust_delay_label);
    o_.delay = make(L"EDIT", L"", box | ES_RIGHT, win::adjust_delay);
    o_.delay_unit = list(win::adjust_delay_unit, {words::milliseconds, words::samples});
    o_.delay_other = make(L"STATIC", L"", label | SS_ENDELLIPSIS, win::adjust_delay_other);
    o_.line = make(L"STATIC", L"", label | SS_NOTIFY, win::output_line);
    for (HWND control : {o_.input, o_.trim_unit, o_.delay_other, o_.line})
        colours_[control] = grey_;
}

// Every message must identify the tool by HWND (PLUG-67). The tooltip
// control copies the text and subclasses the tool only when adding it.
void Editor::tooltip(HWND control, UINT message, const wchar_t* text) {
    if (!tips_ || !control)
        return;
    TOOLINFOW info{};
    info.cbSize = sizeof info;
    info.uFlags = TTF_IDISHWND;
    if (message == TTM_ADDTOOLW)
        info.uFlags |= TTF_SUBCLASS;
    info.hwnd = hwnd_;
    info.uId = reinterpret_cast<UINT_PTR>(control);
    info.lpszText = const_cast<wchar_t*>(text);
    SendMessageW(tips_, message, 0, reinterpret_cast<LPARAM>(&info));
}

void Editor::add_tip(HWND control, const std::wstring& text) {
    tooltip(control, TTM_ADDTOOLW, text.c_str());
}

void Editor::set_tip(HWND control, const std::wstring& text) {
    tooltip(control, TTM_UPDATETIPTEXTW, text.c_str());
}

// Windows gives a greyed control's mouse messages to its parent, so its own tip
// never shows. Start Blind Test and Match timing say why they are greyed: an
// area of the parent, empty while they are not, carries the same words.
void Editor::show_greyed_tips() {
    if (!tips_)
        return;
    for (const auto& [control, words] : {std::pair(c_.start, crlf(wide(comparison_.start.help))),
                                         std::pair(c_.timing, wide(comparison_.timing_help))}) {
        if (!control)
            continue;
        TOOLINFOW info{};
        info.cbSize = sizeof info;
        info.uFlags = TTF_SUBCLASS;
        info.hwnd = GetParent(control);
        info.uId = static_cast<UINT_PTR>(GetDlgCtrlID(control));
        const LONG_PTR style = GetWindowLongPtrW(control, GWL_STYLE);
        if ((style & WS_VISIBLE) && (style & WS_DISABLED)) {
            GetWindowRect(control, &info.rect);
            MapWindowPoints(nullptr, info.hwnd, reinterpret_cast<POINT*>(&info.rect), 2);
        }
        auto text = words;
        info.lpszText = text.data();
        TOOLINFOW held = info;
        held.lpszText = nullptr;
        if (!SendMessageW(tips_, TTM_GETTOOLINFOW, 0, reinterpret_cast<LPARAM>(&held)))
            SendMessageW(tips_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
        SendMessageW(tips_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&info));
        SendMessageW(tips_, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&info));
    }
}

// Remove the tip before the handle can be reused.
void Editor::drop_tip(HWND control) {
    tooltip(control, TTM_DELTOOLW, nullptr);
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
    // PLUG-116: the status's slot changes only with the font.
    status_slot_ = 0;
    for (const auto& word : status_slot_words())
        status_slot_ = std::max(status_slot_, extent(strong_, wide(word)).cx);
}

void Editor::scale_to(double scale, std::optional<MonitorMetrics> monitor) {
    const double before = scale_;
    scale_ = scale > 0 ? scale : 1;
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
        for (HWND control : {name_, previous_, next_})
            font(control, heading_);
        font(status_, strong_);
        font(headline_, strong_);
        font(audio_heading_, strong_);
        font(list_heading_, strong_);
        font(list_, body_);
        font(c_.question, strong_);
        font(c_.levels, body_);
        font(c_.timing, body_);
        font(c_.start, body_);
        for (HWND control : c_.rounds)
            font(control, body_);
        font(c_.with, body_);
        for (std::size_t i = 0; i < 2; ++i) {
            font(c_.play[i], body_);
            font(c_.playing[i], strong_);
            font(c_.detail[i], small_);
            font(c_.keep[i], body_);
        }
        for (HWND control : {choose_, bypass_, message_, problem_fix_, problem_choose_,
                             description_, show_label_, reference_toggle_, diagnostics_, log_})
            font(control, body_);
        // EDGE-20: Speakers'.
        for (HWND control :
             {o_.summary, o_.clear_peaks, o_.never, o_.clear_solo, o_.reset_all, o_.reset_one,
              o_.name_label, o_.name, o_.polarity_label, o_.polarity, o_.trim_label, o_.trim,
              o_.trim_unit, o_.delay_label, o_.delay, o_.delay_unit})
            font(control, body_);
        font(o_.heading, strong_);
        for (HWND button : workspace_buttons_)
            font(button, body_);
        font(beside_, body_);
        for (HWND control :
             {watch_note_, o_.input, o_.delay_other, o_.line, title_, list_line_, mix_note_,
              reference_, measure_box_, problem_fix_copied_, diagnostics_copied_, match_advice_,
              width_note_, report_delay_, delay_note_})
            font(control, small_);
        measured_wide_ = -1;
        // EDGE-2 step 7: Response's controls; its figures and secondary
        // words in the small size, as on macOS.
        for (HWND control : {r_.view_label, r_.view, r_.input_label, r_.input, r_.bands, r_.routing,
                             r_.try_line, r_.advisory, problem_example_})
            font(control, body_);
        for (HWND control : {r_.start, r_.whole, r_.cursor, r_.options, r_.copied, r_.caption,
                             r_.plot_below, r_.more_toggle, r_.more, r_.decay_toggle, r_.decay})
            font(control, small_);
        font(r_.headline, strong_);
        for (HWND button : r_.legend)
            font(button, small_);
        for (auto& s : settings_) {
            for (HWND control : {s.label, s.control, s.value, s.unit_label})
                font(control, body_);
            for (HWND control : {s.low_label, s.middle_label, s.high_label})
                font(control, small_);
            if (s.list && s.control)
                SendMessageW(s.control, CB_SETMINVISIBLE, s.choices.size(), 0);
        }
        font(match_, strong_);
        font(match_note_, body_);
        if (stereo_width_ != SIZE_MAX)
            font(settings_[stereo_width_].label, strong_);
        // PLUG-119: Latency's line in the small type. Its menu keeps the
        // body font, which makes it as tall as the others and its open list
        // as easy to read; paint_quiet_menu() writes the choice small.
        if (latency_ != SIZE_MAX) {
            const Setting& s = settings_[latency_];
            for (HWND control : {s.label, s.value})
                font(control, small_);
            int widest = 0;
            for (const auto& item : s.choices)
                widest = std::max(widest, extent(body_, item).cx);
            if (s.control)
                SendMessageW(s.control, CB_SETDROPPEDWIDTH, widest + px(24), 0);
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
    plot_.set_style(small_, scale_, contrast_);
    outputs_.set_style({.title = strong_, .box = body_, .words = small_}, scale_, contrast_);
    for (HGDIOBJ object : old)
        if (object)
            DeleteObject(object);
    make_icon(); // The symbol at this DPI.
    speakers_least_ = measure_speakers();
    if (!hwnd_) {
        open_at_size(monitor); // What getSize() gives the host.
        return;
    }
    // PLUG-110: while the host attaches the view, the opening size at the
    // window's own DPI, if the host's scale gave another. Once open, a new
    // scale (the system's or the host's, never the content's) asks for the
    // same size in units at it, as the VST3 SDK asks of a view that takes
    // setContentScaleFactor; the window then lays itself out for the size
    // the host gives. A size asked for here is not the user's.
    if (plugFrame && (attaching_ || before != scale_)) {
        ViewRect wanted(0, 0, px(width_), px(height_));
        if (!attaching_)
            wanted =
                ViewRect(0, 0, static_cast<int32>(std::lround(rect.getWidth() * scale_ / before)),
                         static_cast<int32>(std::lround(rect.getHeight() * scale_ / before)));
        if (wanted.getWidth() != rect.getWidth() || wanted.getHeight() != rect.getHeight()) {
            const bool was = attaching_;
            attaching_ = true;                    // checkSizeConstraint() keeps no check meanwhile.
            plugFrame->resizeView(this, &wanted); // The host's onSize() follows, or not.
            attaching_ = was;
        }
    }
    if (!hwnd_)
        return; // The host removed the view meanwhile.
    width_ = window_width(rect.getWidth() / scale_);
    height_ = rect.getHeight() / scale_;
    if (before != scale_)
        size_routing_columns();
    SetWindowPos(hwnd_, nullptr, 0, 0, rect.getWidth(), rect.getHeight(),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    show_workspaces();
}

// PLUG-110: the size the window opens at, which getSize() gives the host
// before it attaches the view: the size the user last gave a window, or
// 560 by 640 units, within the work area of the host window's monitor
// less the host's frame (PLUG-120), and no shorter than the least height.
// A size the screen limits is not the user's, so it is not remembered.
void Editor::open_at_size(std::optional<MonitorMetrics> measured) {
    // PLUG-120, PLUG-124: clamp the remembered size to the host monitor's work
    // area and convert to pixels at scale_ (the host monitor's DPI, or the
    // host's explicit content scale when setContentScaleFactor ran).
    const auto monitor = measured ? *measured : opening_monitor(scale_);
    const double monitor_scale = monitor.scale > 0 ? monitor.scale : scale_;
    const double remembered_width = preferences_.window_width;
    const double remembered_height = preferences_.window_height;
    width_ = window_width(remembered_width);
    const auto opening =
        opening_size({remembered_width, remembered_height},
                     {monitor.work_width / monitor_scale, monitor.work_height / monitor_scale},
                     least_pixels(width_) / scale_);
    width_ = window_width(opening.width);
    height_ = opening.height;
    rect = ViewRect(0, 0, px(opening.width), px(opening.height));
}

Editor::Extent Editor::extent(HFONT font, const std::wstring& text) const {
    SIZE size{0, 0};
    const auto old = SelectObject(measure_, font);
    const std::wstring measured = text.empty() ? L"X" : text;
    GetTextExtentPoint32W(measure_, measured.c_str(), static_cast<int>(measured.size()), &size);
    SelectObject(measure_, old);
    return {text.empty() ? 0 : static_cast<int>(size.cx), static_cast<int>(size.cy)};
}

// The height of `text` in a box like Technical details', `wide` pixels wide,
// to the bottom of its last line with text (it ends with a line break).
int Editor::box_text_height(const std::wstring& text, int wide) {
    const auto last = text.find_last_not_of(L"\r\n");
    if (last == std::wstring::npos)
        return 0;
    if (!measure_box_)
        return wrapped_height(small_, text, wide - px(4));
    if (wide == measured_wide_ && text == measured_text_)
        return measured_height_;
    SetWindowPos(measure_box_, nullptr, 0, 0, std::max(wide, 1), 30000,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowTextW(measure_box_, text.c_str());
    const auto old = SelectObject(measure_, small_);
    TEXTMETRICW metrics{};
    GetTextMetricsW(measure_, &metrics);
    SelectObject(measure_, old);
    const auto at = SendMessageW(measure_box_, EM_POSFROMCHAR, static_cast<WPARAM>(last), 0);
    measured_text_ = text;
    measured_wide_ = wide;
    measured_height_ = static_cast<short>(HIWORD(at)) + static_cast<int>(metrics.tmHeight);
    return measured_height_;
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

// What every pass of the layout shares (PLUG-121), measured once by
// measure_layout(), in pixels.
struct Editor::Measures {
    int client_w = 0, client_h = 0; // The window's own size.
    int left = 0;                   // The margin.
    // The width inside the margins: the layout's, the workspace's and the
    // top line's.
    int body_full = 0, workspace_full = 0, top_full = 0;
    // About line_characters a line (reading_width()): in the body, and in
    // the workspace.
    int body_prose = 0, prose = 0;
    int line = 0, small_line = 0, heading_line = 0; // The fonts' lines.
    int button = 0;
    // Playback's rows: the label, the gap and the controls after them.
    int form = 0, gap = 0, content_left = 0, content_wide = 0;
    int bar_high = 0; // A sideways scroll bar's height.
    bool on_speakers = false, on_reverb = false, on_details = false, on_response = false;
    // The problems area: what it says, and its box's parts.
    std::optional<TopMessage> top;
    int inset = 0, symbol = 0, fix_wide = 0, words_left = 0, words_wide = 0;
    int headline_h = 0, explanation_needs = 0;
    bool under = false; // The problem's two buttons stand under its words.
    // What of the explanation stays in view however short the window.
    int keep_needs = 0, least_keep = 0;
    // Response and Speakers: the workspace's width, or, side by side, each its
    // own (EDGE-2).
    bool beside = false;
    int response_full = 0, response_prose = 0;
    int speakers_left = 0, speakers_full = 0, speakers_prose = 0;
    // Speakers' list with every row in view, and the line under its box.
    int rows_h = 0, slot = 0;
    bool details_shown = false;
    int details_h = 0;
    int gain_slot = 0, mix_slot = 0, delay_slot = 0; // Playback's notes' slots.
    // Reverb's: the notes under Match loudness, from under its title.
    int under_title = 0, match_h = 0, match_slot = 0, width_slot = 0;
    int caption_h = 0; // Response's words on what is heard, with their room.
};

// One pass of the layout (PLUG-121): the heights frame_layout() set, where
// each part ends, and in the last pass the controls moved.
struct Editor::Pass {
    bool place_controls = false;
    bool defer = true;
    bool placing = false; // Only the last pass moves anything.
    // DeferWindowPos moves only siblings together: a batch for each parent.
    std::vector<std::pair<HWND, HDWP>> batches;
    bool batch_failed = false;
    int explanation_h = 0, plot_h = 0, list_h = 0;
    int before_plot = 0;  // PLUG-136: the room kept over the plot.
    double fade = 0;      // The cues' height (FrameLayout::fade).
    int playback_top = 0; // In the body.
    // Where each part ends: the top line in the window; the top of the
    // body (the description, the bar, the problem), the workspace's content
    // and playback, each from its own top.
    int top_line_end = 0, top_end = 0, content_end = 0, playback_end = 0;
    // The workspace's own height, and Speakers' beside it, in content_end.
    int main_end = 0, column_end = 0;
    int plot_top = 0; // Response's plot, in the workspace.

    void move(HWND control, int x, int y, int w, int h, UINT flags) {
        if (!control)
            return;
        const HWND parent = GetParent(control);
        if (place_controls && defer && !batch_failed) {
            auto found = std::ranges::find(batches, parent, &std::pair<HWND, HDWP>::first);
            if (found == batches.end()) {
                batches.emplace_back(parent, BeginDeferWindowPos(0));
                found = batches.end() - 1;
            }
            if (found->second)
                found->second = DeferWindowPos(found->second, control, nullptr, x, y, w, h, flags);
            batch_failed = batch_failed || !found->second;
            return;
        }
        if (!batch_failed)
            SetWindowPos(control, nullptr, x, y, w, h, flags);
    }
    // VST3-52: a control moved or resized paints itself again. Windows
    // would keep its old pixels instead, from its old top left, which a
    // label whose words are not at its left (the status word, right-aligned)
    // shows in the wrong place, cut at its edge or not at all.
    void put(HWND control, int x, int y, int w, int h, bool shown = true) {
        if (!placing || !control)
            return;
        move(control, x, y, std::max(w, 0), std::max(h, 0),
             SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS |
                 (shown ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    }
    // A box's scroll bar only while its text is longer than it shows.
    void scroll_bar(HWND box, bool wanted) const {
        if (!placing || !box)
            return;
        const LONG_PTR style = GetWindowLongPtrW(box, GWL_STYLE);
        const LONG_PTR now = wanted ? (style | WS_VSCROLL) : (style & ~LONG_PTR{WS_VSCROLL});
        if (now == style)
            return;
        SetWindowLongPtrW(box, GWL_STYLE, now);
        SetWindowPos(box, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
};

int Editor::button_wide(const std::wstring& text) const {
    return std::max(extent(body_, text).cx + px(24), px(75));
}

int Editor::quiet_menu_wide(const Setting& s) const {
    int widest = 0;
    for (const auto& item : s.choices)
        widest = std::max(widest, extent(contrast_ ? body_ : small_, item).cx);
    // In high contrast the system draws it, with its border and arrow button.
    return widest + px(contrast_ ? 40 : 2 * quiet_inset + quiet_arrow + 6);
}

int Editor::check_wide(const std::wstring& text) const {
    return extent(body_, text).cx + px(24);
}

// The height of the tallest of `texts` in `font`, `at` pixels wide.
int Editor::tallest(HFONT font, const std::vector<std::string>& texts, int at) const {
    int most = 0;
    for (const auto& t : texts)
        most = std::max(most, wrapped_height(font, crlf(wide(t)), at));
    return most;
}

// PLUG-110 (the stable frame): lays the controls out for content_ in the
// size the window has, which only the user or the host changes, as the
// macOS window does, and returns the window's least height in pixels.
// Without `place` it only measures. The top line keeps the top edge, in
// the window; everything under it is in the body pane, playback (the
// settings) keeping its bottom edge; between them the workspace pane
// shows Response, Speakers, Reverb or Details, scrolling as one when taller than
// its room. frame_layout() shares the height out: the problem's
// explanation gives up height down to what it keeps (what still plays,
// why, the Fix), then the plot down to its least, then the workspace
// scrolls; below the least height the body scrolls under the top line.
// Narrower than the least width, the top line keeps Bypass in the window
// and the body scrolls sideways.
//
// PLUG-121: in parts. measure_layout() measures what every pass shares;
// lay() is one pass, a part at a time; this, the frame, shares out the
// height between passes and places the panes.
int Editor::arrange(bool place_controls, bool defer) {
    const Measures m = measure_layout();
    Pass p;
    p.place_controls = place_controls;
    p.defer = defer;
    // The explanation's and the plot's (or the Routing table's) heights,
    // which frame_layout() sets.
    p.explanation_h = m.keep_needs;
    // EDGE-20: Speakers' list takes the plot's place, but not beside it.
    const bool list = m.on_speakers && !m.beside;
    p.plot_h = m.on_response ? px(plot_height) : m.rows_h;
    p.list_h = m.rows_h;

    // The parts' heights with the explanation at what it keeps and the plot
    // at its own height.
    lay(p, m);
    const int playback_h = p.playback_end - p.playback_top;
    // PLUG-110: the least height, from the controls' sizes at this DPI and
    // text size, never from what they show (least_height()): the box's
    // border, padding and the gap under its headline; lines of the
    // headline's, the explanation's and the description's fonts; playback,
    // whose notes have slots of their own.
    const int least =
        static_cast<int>(std::ceil(least_height({.top_line = p.top_line_end / scale_,
                                                 .bar = m.button / scale_,
                                                 .headline = extent(strong_, L"Xg").cy / scale_,
                                                 .box = (2 + 2 * m.inset + px(4)) / scale_,
                                                 .three_lines = (3 * m.line + px(4)) / scale_,
                                                 .description = m.line / scale_,
                                                 .playback = playback_h / scale_}) *
                                       scale_ -
                                   1e-6));
    if (!place_controls)
        return least;
    // Sideways, the body scrolls while the window is narrower than the
    // layout, its scroll bar taking from the height.
    const bool sideways = m.client_w < px(width_);
    const int height_given = m.client_h - (sideways ? m.bar_high : 0);
    // PLUG-117: what changed since the last layout decides whether it is
    // kept.
    const double shortest_plot =
        m.on_response ? shortest_plot_height(response_, m.small_line / scale_) : 0;
    const FrameKey key{.width = static_cast<double>(m.client_w),
                       .height = static_cast<double>(m.client_h),
                       .scale = scale_,
                       .top = static_cast<double>(p.top_end - m.keep_needs),
                       .message = message_count_,
                       .workspace = static_cast<std::size_t>(shown().workspace),
                       .beside = m.beside,
                       .filter = m.on_response && !response_.nothing,
                       .drawn = m.on_response && response_.message.empty(),
                       .view = static_cast<int>(response_.view),
                       .input = response_.input,
                       .caption = static_cast<double>(m.caption_h),
                       .outputs = m.on_speakers ? output_rows() : 0};
    const FrameChange change = frame_change(laid_key_, key);
    const bool held = laid_ && keeps_layout(change);
    const bool refill = held && change == FrameChange::choice;
    const auto f =
        frame_layout({.height = height_given / scale_,
                      .top_line = p.top_line_end / scale_,
                      .top = (p.top_end - m.keep_needs) / scale_,
                      .explanation = m.explanation_needs / scale_,
                      .keep = m.keep_needs / scale_,
                      .least_keep = m.least_keep / scale_,
                      .workspace = p.main_end / scale_,
                      .plot = p.plot_h / scale_,
                      .plot_least = m.on_response ? least_plot_height(response_) : least_plot,
                      .above_plot = p.plot_top / scale_,
                      .plot_whole = shortest_plot,
                      .list = list,
                      .playback = playback_h / scale_,
                      .held = held ? &*laid_ : nullptr,
                      .refill = refill});
    // In whole pixels, rounded down, so the parts never take more room
    // than the window has.
    const auto down = [&](double units) {
        return static_cast<int>(std::floor(units * scale_ + 1e-6));
    };
    if (m.keep_needs > 0)
        p.explanation_h = std::clamp(down(f.explanation), m.least_keep, m.explanation_needs);
    if (list)
        p.plot_h = p.list_h = down(f.plot);
    else if (p.plot_h > 0) {
        p.plot_h = down(f.plot);
        p.before_plot = static_cast<int>(std::ceil(f.before_plot * scale_ - 1e-6));
        p.fade = f.fade;
    }
    lay(p, m);
    const int body_h = std::max(height_given - p.top_line_end, 0);
    int workspace_h = 0;
    // The list beside Response has its own height, from the room alone: what
    // Response opens or closes moves nothing in Speakers.
    const auto list_beside = [&](int room) {
        if (!m.beside || p.list_h == 0)
            return;
        p.list_h = down(column_list_height(room / scale_, (p.column_end - p.list_h) / scale_,
                                           m.rows_h / scale_));
        lay(p, m);
    };
    if (!f.forced) {
        // Playback keeps the bottom edge; what rounding left goes to the
        // plot while the workspace does not scroll.
        p.playback_top = body_h - playback_h;
        workspace_h = std::max(p.playback_top - p.top_end, 0);
        const int grown = p.plot_h + workspace_h - p.main_end;
        const int most = list ? std::min(grown, m.rows_h) : grown;
        if (p.plot_h > 0 && (!held || refill) && most > p.plot_h) {
            p.plot_h = most;
            if (list)
                p.list_h = most;
            lay(p, m);
        }
        body_content_ = body_h;
        list_beside(workspace_h);
    } else {
        list_beside(0);
        // Below the least height: the workspace whole, the body scrolling.
        workspace_h = p.content_end;
        p.playback_top = p.top_end + workspace_h;
        body_content_ = p.playback_top + playback_h;
    }
    workspace_content_ = p.content_end;
    // Each pane keeps its place, within what it now holds.
    const int wide_content = px(width_);
    workspace_scroll_ =
        std::clamp(workspace_scroll_, 0, std::max(workspace_content_ - workspace_h, 0));
    body_scroll_ = std::clamp(body_scroll_, 0, std::max(body_content_ - body_h, 0));
    body_hscroll_ = std::clamp(body_hscroll_, 0, std::max(wide_content - m.client_w, 0));
    p.placing = true;
    lay(p, m);
    // What is in view now, kept until a change other than a display update.
    laid_ = f;
    laid_->explanation = p.explanation_h / scale_;
    laid_->plot = p.plot_h / scale_;
    laid_->before_plot = p.before_plot / scale_;
    laid_key_ = key;
    // The panes: the body under the top line, the workspace in its sheet;
    // each sheet as tall as what it holds, where its pane is scrolled to.
    const int client_w = m.client_w, client_h = m.client_h;
    const int sheet_w = std::max(wide_content, client_w);
    p.move(body_view_, 0, p.top_line_end, client_w, client_h - p.top_line_end,
           SWP_NOZORDER | SWP_NOACTIVATE);
    p.move(body_sheet_, -body_hscroll_, -body_scroll_, sheet_w, std::max(body_content_, body_h),
           SWP_NOZORDER | SWP_NOACTIVATE);
    p.move(workspace_view_, 0, p.top_end, sheet_w, workspace_h, SWP_NOZORDER | SWP_NOACTIVATE);
    p.move(workspace_sheet_, 0, -workspace_scroll_, sheet_w,
           std::max(workspace_content_, workspace_h), SWP_NOZORDER | SWP_NOACTIVATE);
    // A failed DeferWindowPos discards every queued move. Repeat the layout
    // with immediate positioning so every child still gets its intended bounds.
    for (auto& [parent, batch] : p.batches)
        if (batch && !EndDeferWindowPos(batch))
            p.batch_failed = true;
    if (p.batch_failed)
        return arrange(true, false);
    // The scroll bars, shown only while there is more than the pane shows.
    const auto bar = [](HWND scrolled, int kind, int content, int shown, int at) {
        if (!scrolled)
            return;
        SCROLLINFO info{};
        info.cbSize = sizeof info;
        info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        info.nMax = std::max(content - 1, 0);
        info.nPage = static_cast<UINT>(std::max(shown, 0));
        info.nPos = at;
        SetScrollInfo(scrolled, kind, &info, TRUE);
    };
    bar(workspace_view_, SB_VERT, workspace_content_, workspace_h, workspace_scroll_);
    bar(body_view_, SB_VERT, body_content_, body_h, body_scroll_);
    bar(body_view_, SB_HORZ, wide_content, client_w, body_hscroll_);
    show_cues();
    place_steps_tip();
    return least;
}

// One pass of the layout, a part at a time; only the last pass, `placing`,
// moves anything.
void Editor::lay(Pass& p, const Measures& m) {
    if (p.placing) {
        separators_.clear();
        reverb_separator_.reset();
        dot_ = box_ = icon_rect_ = playing_box_ = RECT{};
    }
    p.top_line_end = lay_top_line(p, m);
    p.top_end = lay_body_top(p, m);
    // The workspace, in its sheet, from its top.
    int y = lay_response(p, m, 0);
    if (const int end = lay_speakers(p, m, m.beside ? 0 : y); m.beside)
        p.column_end = end;
    else
        y = end;
    y = lay_reverb(p, m, y);
    p.main_end = lay_details(p, m, y);
    p.content_end = std::max(p.main_end, p.column_end);
    p.playback_end = lay_playback(p, m);
}

// What every pass of the layout shares (PLUG-121): measured once, from the
// fonts, the DPI and what the window shows.
Editor::Measures Editor::measure_layout() {
    Measures m;
    // The window's own size, in pixels: the host's, or before it is
    // attached the opening size.
    m.client_w = px(width_);
    m.client_h = px(height_);
    if (hwnd_) {
        RECT client;
        GetClientRect(hwnd_, &client);
        m.client_w = client.right;
        m.client_h = client.bottom;
    }
    const int left = px(margin);
    m.left = left;
    // The width inside the margins: the layout's, the workspace's (less
    // what its scroll bar takes from the margin) and the top line's (no
    // wider than the window, so Bypass stays in it).
    const int body_full = full_width();
    m.body_full = body_full;
    m.workspace_full = workspace_width();
    m.top_full = std::clamp(m.client_w - 2 * left, 0, body_full);
    // EDGE-2 (jrp, 21 December 2026): the plot, the tables and the file
    // names take a wider window's width; prose and the settings' rows keep
    // to about line_characters a line (reading_width()): in the body, and
    // in the workspace beside its scroll bar.
    const double character = extent(body_, L"abcdefghijklmnopqrstuvwxyz").cx / 26.0;
    const auto reading = [&, extra = body_full - px(inner)](int wide) {
        return static_cast<int>(std::floor(reading_width(wide, extra, character)));
    };
    const int body_prose = reading(body_full);
    m.body_prose = body_prose;
    const int prose = reading(m.workspace_full);
    m.prose = prose;
    const int line = extent(body_, L"Xg").cy;
    m.line = line;
    m.small_line = extent(small_, L"Xg").cy;
    m.heading_line = extent(heading_, L"Xg").cy;
    m.button = std::max(px(button_height), line + px(8));
    m.form = px(form_label);
    m.gap = px(form_gap);
    m.content_left = left + m.form + m.gap;
    m.content_wide = body_prose - m.form - m.gap;
    const auto dpi = static_cast<UINT>(px(96));
    m.bar_high = GetSystemMetricsForDpi(SM_CYHSCROLL, dpi);
    const ShownWorkspaces now = shown();
    m.on_speakers = now.shows(Workspace::speakers);
    m.on_reverb = now.shows(Workspace::reverb);
    m.on_details = now.shows(Workspace::details);
    m.on_response = now.shows(Workspace::response);
    m.beside = now.beside;
    m.response_full = response_width();
    m.speakers_left = left + (now.beside ? m.response_full + px(column_gap) : 0);
    m.speakers_full = now.beside ? speakers_least_ : m.workspace_full;
    m.response_prose = std::min(prose, m.response_full);
    m.speakers_prose = std::min(prose, m.speakers_full);

    // What each part needs. The problems area: the symbol, the words and
    // the widest fix, inside the box's border.
    m.top = message_now();
    const auto& top = m.top;
    m.inset = px(padding);
    m.symbol = px(icon);
    m.fix_wide =
        std::max(button_wide(wide(words::copy_diagnostics)), button_wide(wide(words::choose_file)));
    m.words_left = left + 1 + m.inset + m.symbol + px(8);
    // The box, its words and its fix keep to the readable width together.
    // PLUG-119: with nothing loaded the two buttons stand under the words,
    // which take the whole width, as with a folder of several filters
    // (EDGE-19).
    m.under = top && (top->start || top->action == WindowAction::step_through);
    const int words_wide =
        body_prose - 2 - 2 * m.inset - m.symbol - px(8) - (m.under ? 0 : m.fix_wide + px(8));
    m.words_wide = words_wide;
    const std::wstring headline = top ? crlf(wide(top->headline)) : std::wstring();
    const std::wstring explanation = top ? message_text(*top) : std::wstring();
    m.headline_h = top ? std::max(line, wrapped_height(strong_, headline, words_wide)) : 0;
    m.explanation_needs =
        explanation.empty() ? 0 : wrapped_height(body_, explanation, words_wide - px(4)) + px(4);
    // What of it stays in view however short the window
    // (explanation_heights()): what still plays, why, and the Fix
    // (kept_message(), before Cause and the note), and at least three
    // lines; three, when a long reason leaves no room for the rest.
    if (top && !explanation.empty()) {
        const auto e = explanation_heights(
            m.explanation_needs,
            wrapped_height(body_, message_text(kept_message(*top)), words_wide - px(4)) + px(4),
            3 * line + px(4));
        m.keep_needs = static_cast<int>(e.keep);
        m.least_keep = static_cast<int>(e.least_keep);
    }
    // Speakers' list, and the slot of the line under its Adjust box: as high
    // as its longest text.
    m.rows_h = m.on_speakers ? outputs_.natural_height(output_rows()) : 0;
    if (m.on_speakers)
        for (const auto& text : outputs_line_texts())
            m.slot =
                std::max(m.slot, wrapped_height(small_, L"\u26A0 " + wide(text), m.speakers_prose));
    // Technical details, when shown, whole, measured by a box like theirs.
    m.details_shown = m.on_details && reference_shown_;
    m.details_h = m.details_shown ? box_text_height(details_text(), prose) + px(4) : 0;
    // PLUG-110: the slots the notes in playback keep, the height of their
    // longest texts (jrp, 22 December 2026: every note whole), so a change
    // of Gain mode, of the dry signal or of Latency moves no control.
    m.gain_slot = tallest(small_, gain_note_texts(), m.content_wide);
    m.mix_slot = tallest(small_, mix_note_texts(), m.content_wide);
    m.delay_slot = delay_note_ ? tallest(small_, filter_delay_note_texts(), m.content_wide) : 0;
    if (m.on_reverb) {
        // The slot has room for what shows now too: a file's name can be
        // longer than most.
        const auto& reverb = content_.reverb;
        m.under_title = px(18);
        const int wide_notes = prose - m.under_title;
        m.match_h = wrapped_height(body_, crlf(wide(reverb.match)), wide_notes);
        m.match_slot =
            std::max(tallest(body_, match_note_texts(), wide_notes) + px(4) +
                         tallest(small_, match_advice_texts(), wide_notes),
                     m.match_h + px(4) + tallest(small_, {reverb.match_advice}, wide_notes));
        m.width_slot = tallest(small_, width_note_texts(), prose - m.form - m.gap);
    }
    // PLUG-119: while they show, they keep the room their longest words
    // need, so that moving Mix moves nothing.
    if (m.on_response && !response_.heard.empty())
        m.caption_h =
            std::max(wrapped_height(small_, crlf(wide(response_.heard)), m.response_prose),
                     wrapped_height(small_, crlf(wide(response_.heard_room)), m.response_prose));
    return m;
}

// The top line, in the window, to its end (PLUG-121: a part of lay()).
int Editor::lay_top_line(Pass& p, const Measures& m) {
    const WindowContent& c = content_;
    const int left = m.left;
    const int line = m.line;
    const int heading_line = m.heading_line;
    const int button = m.button;
    const int full = m.top_full;
    int y = px(14);

    // The top line: Choose Filter, the filter's name, the status's dot
    // and word, and Bypass at the end.
    // PLUG-110: in a window the host keeps narrower than the least
    // width, Bypass stays at the end: the name gives way first, then
    // the status (the problems area says it too), then Choose Filter,
    // each back as the window widens, as on macOS.
    const int top_line = std::max(button, heading_line);
    const int choose_wide = button_wide(wide(words::choose_filter)) + px(16);
    const bool bypassable = parameter(bypass_id) != nullptr;
    const int bypass_wide = check_wide(wide(words::bypass));
    const int bypass_left = left + full - bypass_wide;
    p.put(bypass_, bypass_left, y + (top_line - px(check_height)) / 2, bypass_wide,
          px(check_height), bypassable);
    const int before_bypass = bypassable ? bypass_left - px(layout::before_bypass) : left + full;
    // PLUG-116: the status's slot, as wide as its widest ordinary word
    // (status_slot_words()), the word written from its start: a change
    // of status moves neither it nor the name, and the label keeps its
    // size. A rarer, wider word widens it while it shows.
    const int status_wide = std::max(status_slot_, extent(strong_, wide(c.status_name)).cx) + px(2);
    const int status_left = before_bypass - status_wide;
    const int dot_size = px(dot);
    const int step_wide = px(layout::step_button);
    const int steps_wide = px(layout::before_steps) + 2 * step_wide;
    // What of it the room has (top_line_fit()), in units.
    const auto fits = top_line_fit(full / scale_, choose_wide / scale_, steps_wide / scale_,
                                   (dot_size + px(5) + status_wide) / scale_,
                                   bypassable ? bypass_wide / scale_ : 0);
    const bool status_fits = fits.status;
    const bool choose_fits = fits.choose;
    p.put(choose_, left, y + (top_line - button) / 2, choose_wide, button, choose_fits);
    const int steps_left = left + choose_wide + px(layout::before_steps);
    const int steps_top = y + (top_line - button) / 2;
    p.put(previous_, steps_left, steps_top, step_wide, button, fits.steps);
    p.put(next_, steps_left + step_wide, steps_top, step_wide, button, fits.steps);
    if (p.placing)
        steps_box_ =
            fits.steps ? RECT{steps_left, steps_top, steps_left + 2 * step_wide, steps_top + button}
                       : RECT{};
    p.put(status_, status_left, y + (top_line - line) / 2, status_wide, line, status_fits);
    const int dot_top = y + (top_line - dot_size) / 2;
    if (p.placing && status_fits && c.symbol != StatusSymbol::none)
        dot_ =
            RECT{status_left - dot_size - px(5), dot_top, status_left - px(5), dot_top + dot_size};
    const int name_left =
        left + choose_wide + (fits.steps ? steps_wide : 0) + px(layout::after_choose);
    // Not in a room of a few pixels, as a window narrower than the least can
    // leave, where not even its "..." would be whole.
    const int name_wide = std::max(status_left - dot_size - px(16) - name_left, 0);
    p.put(name_, name_left, y + (top_line - heading_line) / 2, name_wide, heading_line,
          status_fits && name_wide >= px(24));
    y += top_line + px(8);
    return y;
}

// The top of the body, in its sheet: the description, the bar and the
// problem, to the workspace's top.
int Editor::lay_body_top(Pass& p, const Measures& m) {
    const int left = m.left;
    const int body_prose = m.body_prose;
    const int line = m.line;
    const int small_line = m.small_line;
    const int button = m.button;
    const auto& top = m.top;
    const int inset = m.inset;
    const int symbol = m.symbol;
    const int fix_wide = m.fix_wide;
    const int words_left = m.words_left;
    const int words_wide = m.words_wide;
    const int headline_h = m.headline_h;
    const int explanation_needs = m.explanation_needs;
    const int full = m.body_full;
    int y = 0;

    // EDGE-4: the filters compared: the question with its boxes at the end,
    // then a side for each, its button or its status with a line under it.
    if (comparison_.shown) {
        // As high during a blind comparison, whose sides take the others' place.
        const bool blind = comparison_.blind;
        const int box = px(check_height), high = std::max(line, button);
        int end = left + full;
        const int start = button_wide(wide(comparison_.start.title));
        p.put(c_.start, end - start, y + (high - button) / 2, start, button, !blind);
        if (!blind)
            end -= start + px(12);
        for (const auto& [control, shown] :
             {std::pair{c_.timing, comparison_.timing_shown}, {c_.levels, !blind}}) {
            const int needs = check_wide(window_text(control));
            p.put(control, end - needs, y + (high - box) / 2, needs, box, shown);
            if (shown)
                end -= needs + px(12);
        }
        p.put(c_.question, left, y + (high - line) / 2, end - left, line);
        y += high + px(6);
        const int across = side_wide(full);
        const bool chooses = comparison_.compare_with.shown;
        const int with = button_wide(window_text(c_.with));
        for (std::size_t i = 0; i < 2; ++i) {
            const int x = i == 0 ? left : left + full - across;
            const bool plays = comparison_.sides[i].plays;
            p.put(c_.play[i], x, y, across, button, !plays);
            p.put(c_.playing[i], x + px(8), y + (button - line) / 2, across - px(16), line, plays);
            if (p.placing && plays)
                playing_box_ = RECT{x, y, x + across, y + button};
            p.put(c_.detail[i], x, y + button + px(2), across, small_line);
            // In the middle of its side, away from the button that only plays.
            const int keep = button_wide(wide(comparison_.keep[i].title));
            p.put(c_.keep[i], x + (across - keep) / 2, y + button + px(2) + small_line + px(6),
                  keep, button, comparison_.versions);
            if (!plays)
                p.put(c_.with, x + (across - with) / 2, y + button + px(2) + small_line + px(6),
                      with, button, chooses);
        }
        question_wide_ = end - left;
        int x = left;
        for (std::size_t i = 0; i < c_.rounds.size(); ++i) {
            const int needs = button_wide(wide(comparison_.rounds[i].title));
            p.put(c_.rounds[i], x, y + button + px(2) + small_line + px(6), needs, button, blind);
            x += needs + px(8);
        }
        if (p.placing)
            write_comparison(); // Cut to the width they now have.
        if (comparison_.versions || blind || chooses)
            y += px(6) + button;
        y += button + px(2) + small_line + px(layout::under_description);
    } else {
        p.put(c_.question, 0, 0, 0, 0, false);
        p.put(c_.levels, 0, 0, 0, 0, false);
        p.put(c_.timing, 0, 0, 0, 0, false);
        p.put(c_.start, 0, 0, 0, 0, false);
        p.put(c_.with, 0, 0, 0, 0, false);
        for (HWND control : c_.rounds)
            p.put(control, 0, 0, 0, 0, false);
        for (std::size_t i = 0; i < 2; ++i)
            for (HWND control : {c_.play[i], c_.playing[i], c_.detail[i], c_.keep[i]})
                p.put(control, 0, 0, 0, 0, false);
    }

    // The filter described, and the watch note at the end of its line.
    // PLUG-110: its line keeps its room with nothing to say, so the bar
    // under it never moves.
    {
        const std::wstring description = description_text();
        const auto note = line_note();
        const auto needs = [&](const std::string& text) {
            return extent(small_, wide(text)).cx + px(2);
        };
        const int described = extent(body_, description).cx + px(2);
        const bool watched = !note.text.empty();
        const int room = !watched ? 0
                                  : static_cast<int>(note_width(full / scale_, described / scale_,
                                                                needs(note.text) / scale_) *
                                                         scale_ +
                                                     1e-6);
        // PLUG-137: cut to the width it now has, its name alone in the
        // middle; a screen reader and the tooltip have all of it.
        const auto fitted =
            fitted_note(note, [&](const std::string& text) { return needs(text) <= room; });
        const int watch_wide = watched ? std::min(needs(fitted), room) : 0;
        const int description_wide = watched ? std::min(described, full - watch_wide - px(note_gap))
                                             : std::min(described, full);
        if (p.placing) {
            set_text(watch_note_, wide(fitted));
            screen_readers_.name(watch_note_, wide(note.text));
        }
        p.put(description_, left, y, description_wide, line, !description.empty());
        p.put(watch_note_, left + full - watch_wide, y + line - small_line, watch_wide, small_line,
              watched);
        y += line + px(layout::under_description);
    }

    // The bar, centred: "Show:" and the workspaces' buttons, each as
    // wide as the widest with the warning sign. PLUG-110: above the
    // problem, so one coming or going moves it not at all.
    {
        const std::wstring show = wide(words::show);
        const int show_wide = extent(body_, show).cx + px(2);
        int segment = 0;
        for (const auto workspace : workspaces)
            for (const bool named : {true, false})
                segment = std::max(
                    segment, extent(body_, L"\u26A0 " + wide(workspace_name(workspace, named))).cx);
        segment += px(24);
        // EDGE-2: no Speakers while it stands beside Response. The box that puts
        // it there keeps the end of the line, so that ticking it moves nothing
        // under the pointer.
        const ShownWorkspaces now = shown();
        const int bar = show_wide + px(8) +
                        segment * (static_cast<int>(workspaces.size()) - !now.speakers_offered);
        int x = left + (full - bar) / 2;
        p.put(show_label_, x, y + (button - line) / 2, show_wide, line);
        x += show_wide + px(8);
        for (std::size_t i = 0; i < workspaces.size(); ++i) {
            const bool offered = now.speakers_offered || workspaces[i] != Workspace::speakers;
            p.put(workspace_buttons_[i], x, y, segment, button, offered);
            x += offered ? segment : 0;
        }
        const int box =
            std::max(check_wide(wide(beside_title(true))), check_wide(wide(beside_title(false))));
        p.put(beside_, left + full - box, y + (button - px(check_height)) / 2, box,
              px(check_height), beside_fits());
        y += button;
    }

    // The problems area, hidden with nothing to say.
    if (top) {
        y += px(layout::under_bar);
        const int box_top = y;
        const int inside = y + 1 + inset;
        if (p.placing)
            icon_rect_ = RECT{left + 1 + inset, inside, left + 1 + inset + symbol, inside + symbol};
        p.put(headline_, words_left, inside, words_wide, headline_h);
        int words_end = inside + headline_h;
        if (p.explanation_h > 0) {
            p.scroll_bar(message_, explanation_needs > p.explanation_h + 1);
            p.put(message_, words_left, words_end + px(4), words_wide, p.explanation_h);
            words_end += px(4) + p.explanation_h;
        } else {
            p.put(message_, 0, 0, 0, 0, false);
        }
        // Each control is put once: the moves of a pass are carried out together.
        if (!m.under || !top->start)
            p.put(problem_example_, 0, 0, 0, 0, false);
        if (!m.under || top->start)
            p.put(problem_choose_, 0, 0, 0, 0, false);
        if (m.under) {
            // Choose File… and Try an Example, or Step Through Them and Choose
            // File…, side by side under the words.
            words_end += px(10);
            const int first = button_wide(
                wide(top->start ? words::choose_file : fix_title(WindowAction::step_through)));
            const std::wstring second =
                top->start ? std::wstring(example_title) : wide(words::choose_file);
            p.put(problem_fix_, words_left, words_end, first, button);
            p.put(top->start ? problem_example_ : problem_choose_, words_left + first + px(10),
                  words_end, button_wide(second), button);
            words_end += button;
        }
        const bool fixable = top->action != WindowAction::none && !m.under;
        const bool copy_fix = fixable && top->action == WindowAction::copy_diagnostics;
        const bool fix_copied = copy_fix && !window_text(problem_fix_copied_).empty();
        if (!m.under)
            p.put(problem_fix_, left + body_prose - 1 - inset - fix_wide, inside, fix_wide, button,
                  fixable);
        p.put(problem_fix_copied_, left + body_prose - 1 - inset - fix_wide,
              inside + button + px(2), fix_wide, m.small_line, fix_copied);
        const int fix_end = !fixable   ? 0
                            : copy_fix ? inside + button + px(2) + m.small_line
                                       : inside + button;
        const int bottom = std::max({words_end, inside + symbol, fix_end}) + inset + 1;
        if (p.placing)
            box_ = RECT{left, box_top, left + body_prose, bottom};
        // A line across the window sets the problem, which is the whole
        // plug-in's, apart from the workspace.
        y = bottom + px(layout::under_problem);
        if (p.placing)
            separators_.push_back(y);
        y += std::max(px(layout::problem_line), 1);
    } else {
        for (HWND control : {headline_, message_, problem_fix_, problem_fix_copied_,
                             problem_example_, problem_choose_})
            p.put(control, 0, 0, 0, 0, false);
    }
    return y + px(layout::above_workspace);
}

// Response (EDGE-2 step 7), in the workspace's sheet from `y`, from what
// its controls show.
int Editor::lay_response(Pass& p, const Measures& m, int y) {
    const int left = m.left;
    const int prose = m.response_prose;
    const int line = m.line;
    const int small_line = m.small_line;
    const int button = m.button;
    const bool on_response = m.on_response;
    const int full = m.response_full;
    const bool on = on_response;
    const auto& rc = response_;
    const bool drawn = rc.message.empty();
    const bool routing = drawn && rc.view == ResponseView::routing;
    const auto combo_wide = [&](const std::vector<std::wstring>& items) {
        int w = px(60);
        for (const auto& item : items)
            w = std::max(w, extent(body_, item).cx + px(36));
        return w;
    };
    const auto small_check = [&](const std::wstring& text) {
        return extent(small_, text).cx + px(24);
    };
    const auto small_button = [&](const std::wstring& text) {
        return std::max(extent(small_, text).cx + px(20), px(60));
    };
    const int small_button_h = std::max(small_line + px(8), px(21));
    // View and Input, with Scale or Show Bands and then Plot options at the
    // line's end (PLUG-119). Nothing to choose while nothing is loaded.
    const bool chooses = on && !rc.nothing;
    std::vector<std::wstring> names;
    for (const auto v : response_views)
        names.push_back(wide(response_view_name(v)));
    const int view_label_wide = extent(body_, wide(words::view)).cx + px(2);
    const int view_wide = combo_wide(names);
    p.put(r_.view_label, left, y + (button - line) / 2, view_label_wide, line, chooses);
    p.put(r_.view, left + view_label_wide + px(6), y, view_wide,
          button + line * static_cast<int>(names.size() + 1), chooses);
    const int x = left + view_label_wide + px(6) + view_wide + px(14);
    std::vector<std::wstring> inputs;
    for (const auto& i : rc.inputs)
        inputs.push_back(wide(i));
    const bool choose_input = on && drawn && inputs.size() > 1;
    const int input_label_wide = extent(body_, wide(words::input)).cx + px(2);
    const int input_wide = combo_wide(inputs);
    p.put(r_.input_label, x, y + (button - line) / 2, input_label_wide, line, choose_input);
    p.put(r_.input, x + input_label_wide + px(6), y, input_wide,
          button + line * static_cast<int>(std::min<std::size_t>(inputs.size(), 8) + 1),
          choose_input);
    const bool scale = on && drawn && rc.view == ResponseView::impulse;
    const int whole_wide = small_button(wide(words::whole));
    const int start_wide = small_button(wide(words::start));
    const bool bands = on && drawn && rc.view == ResponseView::decay && rc.bands_available;
    const int bands_wide = check_wide(wide(words::show_bands));
    const bool options = on && plot_options_shown(rc);
    const int options_wide = small_button(options_title);
    // In large text the end of the line needs one of its own.
    const int line_end = left + full;
    const int options_x = line_end - options_wide;
    const int extra_wide = scale ? start_wide + whole_wide : bands ? bands_wide : 0;
    const int extra_x = options_x - (extra_wide ? px(8) + extra_wide : 0);
    const int choices_end = choose_input ? x + input_label_wide + px(6) + input_wide : x - px(14);
    if (options && extra_x < choices_end + px(8))
        y += button + px(4);
    const int options_y = y;
    p.put(r_.start, extra_x, y + (button - small_button_h) / 2, start_wide, small_button_h, scale);
    p.put(r_.whole, extra_x + start_wide, y + (button - small_button_h) / 2, whole_wide,
          small_button_h, scale);
    p.put(r_.bands, extra_x, y + (button - px(check_height)) / 2, bands_wide, px(check_height),
          bands);
    p.put(r_.options, options_x, y + (button - small_button_h) / 2, options_wide, small_button_h,
          options);
    if (chooses)
        y += button + px(6);
    // The legend: a swatch and a radio button for each output.
    if (p.placing)
        swatches_.clear();
    const bool legend = on && drawn && !routing && rc.legend.size() > 1;
    int lx = left;
    const int swatch = px(22), row_h = std::max(px(check_height), small_line);
    for (std::size_t k = 0; k < r_.legend.size(); ++k) {
        if (!legend || k >= rc.legend.size()) {
            p.put(r_.legend[k], 0, 0, 0, 0, false);
            continue;
        }
        const int bw = small_check(legend_title(rc.legend[k]));
        if (lx > left && lx + swatch + px(3) + bw > left + full) {
            lx = left;
            y += row_h + px(2);
        }
        if (p.placing)
            swatches_.push_back(
                {RECT{lx, y + row_h / 2 - px(4), lx + swatch, y + row_h / 2 + px(4)},
                 rc.legend[k]});
        p.put(r_.legend[k], lx + swatch + px(3), y, bw, row_h);
        lx += swatch + px(3) + bw + px(14);
    }
    if (legend)
        y += row_h + px(6);
    if (on)
        p.plot_top = y;
    // PLUG-136: where to find a plot that stands under the workspace's edge,
    // where there is room for the words.
    const auto below = plot_below(rc, p.before_plot / scale_, small_line / scale_, p.fade);
    if (p.placing && !below.empty())
        set_text(r_.plot_below, wide(below));
    p.put(r_.plot_below, left, y, full, small_line, on && !below.empty());
    y += p.before_plot;
    // The plot, or the Routing table in its place.
    p.put(r_.plot, left, y, full, p.plot_h, on && !routing);
    p.put(r_.routing, left, y, full, p.plot_h, on && routing);
    if (on)
        y += p.plot_h + px(4);
    // The cursor's line keeps its room while the cursor is hidden, so
    // showing it moves nothing under it, Show Cursor included (PLUG-110).
    const bool has_cursor = on && drawn && !routing;
    // PLUG-118: Copy Data's answer stands at its end, whatever fills the row
    // that has Plot options; above the Routing table, which has no cursor,
    // beside the button.
    const bool answered = options && !window_text(r_.copied).empty();
    const int copied_wide = std::max(extent(small_, wide(words::copied)).cx,
                                     extent(small_, wide(words::copy_failed)).cx) +
                            px(4);
    if (routing)
        p.put(r_.copied, options_x - px(8) - copied_wide, options_y + (button - small_line) / 2,
              copied_wide, small_line, answered);
    else
        p.put(r_.copied, left + full - copied_wide, y, copied_wide, small_line, answered);
    p.put(r_.cursor, left, y, full - (answered ? copied_wide + px(8) : 0), small_line,
          has_cursor && plot_.cursor_shown());
    if (has_cursor)
        y += small_line + px(6);
    // The caption, then the finding about the selected speaker.
    const auto measured = [&](HWND control, HFONT font, const std::wstring& text, bool wanted,
                              int after) {
        const int across = control == r_.decay ? full : prose; // A table, or prose.
        const int h = wanted && !text.empty() ? wrapped_height(font, text, across) : 0;
        p.put(control, left, y, across, h, on && h > 0);
        if (on && h > 0)
            y += h + after;
    };
    p.put(r_.caption, left, y, prose, m.caption_h, m.caption_h > 0);
    if (m.caption_h > 0)
        y += m.caption_h + px(6);
    measured(r_.headline, strong_, crlf(wide(routing ? rc.summary : rc.finding.headline)), true,
             px(3));
    measured(r_.try_line, body_,
             rc.finding.try_line.empty()
                 ? std::wstring()
                 : wide(std::string(words::try_label) + " " + rc.finding.try_line),
             !routing, px(4));
    measured(r_.advisory, body_,
             rc.finding.advisory.empty() ? std::wstring() : L"\u26A0 " + wide(rc.finding.advisory),
             !routing, px(4));
    const std::wstring more = response_more(rc);
    const bool more_toggle = on && !routing && !more.empty();
    const std::wstring decay = response_decay(rc);
    const bool decay_toggle = on && drawn && !decay.empty();
    // The two disclosures side by side, then what is open of them.
    const int more_wide = small_check(wide(rc.finding.more_title));
    const int decay_wide = small_check(wide(words::decay_times_by_band));
    const int decay_x = left + more_wide + px(24);
    const bool one_row = decay_x + decay_wide <= left + full;
    p.put(r_.more_toggle, left, y, more_wide, px(check_height), more_toggle);
    if (more_toggle && decay_toggle && !one_row)
        y += px(check_height) + px(2);
    p.put(r_.decay_toggle, more_toggle && one_row ? decay_x : left, y, decay_wide, px(check_height),
          decay_toggle);
    if (more_toggle || decay_toggle)
        y += px(check_height) + px(2);
    measured(r_.more, small_, more, more_toggle && more_open_, px(4));
    measured(r_.decay, small_, decay, decay_toggle && preferences_.decay_times, px(4));
    return y;
}

// EDGE-2: the least width Speakers needs, in pixels, from the same words and
// gaps as lay_speakers(): the row of what it can undo, or the Adjust box with
// a short Name.
int Editor::measure_speakers() const {
    const auto label = [&](const char* text) { return extent(body_, wide(text) + L":").cx; };
    const int gap = px(8);
    const int undo = check_wide(wide(words::never_unfiltered)) +
                     button_wide(wide(words::clear_solo)) +
                     button_wide(wide(words::reset_all_alignment)) + 2 * gap;
    const int adjust =
        2 * (1 + px(padding)) + std::max(label(words::name), label(words::trim)) + px(6) +
        px(short_name) + px(16) + std::max(label(words::polarity), label(words::delay)) + px(6) +
        px(value_box) + px(4) + px(delay_menu) + gap + extent(small_, L"99999 samples").cx;
    return std::max(undo, adjust);
}

// Speakers, in the workspace's sheet from `y`, or in its column beside
// Response.
int Editor::lay_speakers(Pass& p, const Measures& m, int y) {
    const int left = m.speakers_left;
    const int line = m.line;
    const int button = m.button;
    const int full = m.speakers_full;
    const bool on = m.on_speakers;
    const int gap = px(8);
    const auto words_wide = [&](HWND control) { return extent(body_, window_text(control)).cx; };
    // The summary, then Clear Peaks at the end.
    const int peaks_wide = button_wide(wide(words::clear_peaks));
    p.put(o_.summary, left, y + (button - line) / 2, full - peaks_wide - gap, line, on);
    p.put(o_.clear_peaks, left + full - peaks_wide, y, peaks_wide, button, on);
    // The input's peak under them.
    p.put(o_.input, left, y + button + px(2), full, m.small_line, on);
    if (on)
        y += button + px(2) + m.small_line + px(6);
    // The box, then at the end what undoes: a control with nothing to undo
    // is greyed in its place.
    const int all_wide = button_wide(wide(words::reset_all_alignment));
    const int solo_wide = button_wide(wide(words::clear_solo));
    p.put(o_.reset_all, left + full - all_wide, y, all_wide, button, on);
    p.put(o_.clear_solo, left + full - all_wide - gap - solo_wide, y, solo_wide, button, on);
    p.put(
        o_.never, left, y + (button - px(check_height)) / 2,
        std::min(check_wide(wide(words::never_unfiltered)), full - all_wide - solo_wide - 2 * gap),
        px(check_height), on);
    if (on)
        y += button + gap;
    // The list, then the Adjust box, which stays while the list scrolls.
    const bool rows = on && m.rows_h > 0;
    p.put(o_.list, left, y, full, p.list_h, rows);
    if (rows)
        y += p.list_h + gap;
    const int box_top = y, inset = px(padding), inside = left + 1 + inset;
    const int right = left + full - 1 - inset;
    const int one_wide = button_wide(wide(words::reset_alignment));
    y = box_top + 1 + inset;
    p.put(o_.heading, inside, y + (button - line) / 2, right - one_wide - gap - inside, line, rows);
    p.put(o_.reset_one, right - one_wide, y, one_wide, button, rows);
    y += button + px(6);
    // Two rows of two: Name and Polarity, Trim and Delay, in columns.
    const int first = std::max(words_wide(o_.name_label), words_wide(o_.trim_label)) + px(6);
    const int second = std::max(words_wide(o_.polarity_label), words_wide(o_.delay_label)) + px(6);
    const int number = px(value_box), menu = px(delay_menu), box_high = px(box_height);
    const int label_down = (button - line) / 2, box_down = (button - box_high) / 2;
    const int name_wide = px(m.beside ? short_name : 150), control = inside + first;
    const int beside = control + name_wide + px(16);
    p.put(o_.name_label, inside, y + label_down, first, line, rows);
    p.put(o_.name, control, y + box_down, name_wide, box_high, rows);
    p.put(o_.polarity_label, beside, y + label_down, second, line, rows);
    p.put(o_.polarity, beside + second, y, menu, px(200), rows);
    y += button + px(6);
    p.put(o_.trim_label, inside, y + label_down, first, line, rows);
    p.put(o_.trim, control, y + box_down, number, box_high, rows);
    p.put(o_.trim_unit, control + number + px(4), y + label_down, px(unit_width), line, rows);
    p.put(o_.delay_label, beside, y + label_down, second, line, rows);
    p.put(o_.delay, beside + second, y + box_down, number, box_high, rows);
    const int unit = beside + second + number + px(4);
    p.put(o_.delay_unit, unit, y, menu, px(200), rows);
    const int other = unit + menu + gap;
    p.put(o_.delay_other, other, y + label_down + line - m.small_line, right - other, m.small_line,
          rows);
    y += button + inset + 1;
    if (p.placing)
        adjust_box_ = rows ? RECT{left, box_top, left + full, y} : RECT{};
    y = rows ? y + gap : box_top;
    p.put(o_.line, left, y, m.speakers_prose, m.slot, on);
    return on ? y + m.slot : y;
}

// Reverb, in the workspace's sheet from `y`.
int Editor::lay_reverb(Pass& p, const Measures& m, int y) {
    const int left = m.left;
    const bool on = m.on_reverb;
    const auto& reverb = content_.reverb;
    const int under = left + m.under_title, notes_wide = m.prose - m.under_title;
    p.put(match_, left, y, extent(strong_, wide(words::match_loudness)).cx + px(24),
          px(check_height), on);
    const int note = y + px(check_height) + px(4), advice = note + m.match_h + px(4);
    const int end = note + m.match_slot;
    p.put(match_note_, under, note, notes_wide, m.match_h, on && !reverb.match.empty());
    p.put(match_advice_, under, advice, notes_wide, end - advice,
          on && !reverb.match_advice.empty());
    if (on && match_ && stereo_width_ != SIZE_MAX) {
        y = end + px(10);
        if (p.placing)
            reverb_separator_ = y;
        y += px(13);
    }
    if (stereo_width_ == SIZE_MAX)
        return on && match_ ? end : y;
    const Setting& s = settings_[stereo_width_];
    const int row_h = std::max(px(trackbar_height), px(box_height));
    const int from = left + m.form + m.gap, across = m.prose - m.form - m.gap;
    p.put(s.label, left, y + (row_h - m.line) / 2, m.form, m.line, on);
    const int row_end = lay_slider(p, m, s, from, across, y, row_h, on);
    p.put(width_note_, from, row_end + px(4), across, m.width_slot, on);
    return on ? row_end + px(4) + m.width_slot : y;
}

// Details, in the workspace's sheet from `y`: which instance this is,
// Host and signal, and Technical details.
int Editor::lay_details(Pass& p, const Measures& m, int y) {
    const WindowContent& c = content_;
    const int left = m.left;
    const int prose = m.prose;
    const int line = m.line;
    const int small_line = m.small_line;
    const int button = m.button;
    const int gap = m.gap;
    const bool on_details = m.on_details;
    const bool details_shown = m.details_shown;
    const int details_h = m.details_h;
    const int full = m.workspace_full;
    const bool d = on_details;
    p.put(title_, left, y, full, small_line, d);
    if (d)
        y += small_line + px(8);
    // EDGE-19: a list's entries, or a folder's.
    const bool listed = d && !c.list.empty();
    p.put(list_heading_, left, y, full, line, listed);
    if (listed)
        y += line + px(4);
    const int list_h = listed ? list_high() : 0;
    p.put(list_, left, y, full, list_h, listed);
    if (p.placing && listed)
        size_list_columns();
    const std::string list_words = listed ? list_note(c) : std::string();
    p.put(list_line_, left, y + list_h + px(5), full, small_line, !list_words.empty());
    if (listed)
        y += list_h + (list_words.empty() ? 0 : px(5) + small_line) + px(12);
    p.put(audio_heading_, left, y, full, line, d);
    if (d)
        y += line + px(4);
    const int facts = px(fact_label);
    for (std::size_t i = 0; i < audio_.size(); ++i) {
        const auto& row = audio_[i];
        if (!d || i >= c.audio.size()) {
            for (HWND control : {row.label, row.value, row.note})
                p.put(control, 0, 0, 0, 0, false);
            continue;
        }
        const auto& fact = c.audio[i];
        const int value_left = left + facts + gap, value_wide = prose - facts - gap;
        const int value = std::min(extent(body_, wide(fact.value)).cx + px(2), value_wide);
        const std::wstring note_text = window_text(row.note);
        const int note_left = value_left + value + px(6);
        const int note_wide = std::max(left + prose - note_left, 0);
        const int note_h = wrapped_height(body_, note_text, note_wide);
        p.put(row.label, left, y, facts, line);
        p.put(row.value, value_left, y, value, line);
        p.put(row.note, note_left, y, note_wide, note_h, note_h > 0);
        y += std::max(line, note_h) + px(3);
    }
    if (d)
        y += px(9);
    const int log_wide = button_wide(L"Show Log in Explorer");
    const int copy_wide = button_wide(wide(words::copy_diagnostics));
    const std::wstring toggle = L"Show technical details";
    const int toggle_wide = check_wide(toggle);
    const int copy_x = left + prose - log_wide - px(12) - copy_wide;
    const int copied_left = left + toggle_wide + px(8);
    const int copied_wide = std::max(copy_x - px(8) - copied_left, 0);
    const int min_copied_wide = std::max(extent(small_, wide(words::copied)).cx,
                                         extent(small_, wide(words::copy_failed)).cx) +
                                px(4);
    const bool beside = copied_wide >= min_copied_wide;
    p.put(reference_toggle_, left, y + (button - px(check_height)) / 2, toggle_wide,
          px(check_height), d);
    if (beside) {
        p.put(diagnostics_copied_, copied_left, y + (button - small_line) / 2, copied_wide,
              small_line, d && !window_text(diagnostics_copied_).empty());
    } else {
        p.put(diagnostics_copied_, copy_x, y + button + px(2), copy_wide, small_line,
              d && !window_text(diagnostics_copied_).empty());
    }
    p.put(diagnostics_, copy_x, y, copy_wide, button, d);
    p.put(log_, left + prose - log_wide, y, log_wide, button, d);
    if (d)
        y += button + (beside ? 0 : px(2) + small_line) + px(8);
    p.put(reference_, left, y, prose, details_h, details_shown);
    if (details_shown)
        y += details_h;
    return y;
}

// A slider with its box and unit, `across` pixels from `from` in a row `row_h`
// tall, and the words under its ends. Returns where it ends.
int Editor::lay_slider(Pass& p, const Measures& m, const Setting& s, int from, int across, int y,
                       int row_h, bool shown) {
    const int track = across - px(value_box) - px(unit_width) - px(16);
    p.put(s.control, from, y + (row_h - px(trackbar_height)) / 2, track,
          px(s.middle_label ? ticked_trackbar_height : trackbar_height), shown);
    p.put(s.value, from + track + px(8), y + (row_h - px(box_height)) / 2, px(value_box),
          px(box_height), shown);
    p.put(s.unit_label, from + track + px(8) + px(value_box) + px(8), y + (row_h - m.line) / 2,
          px(unit_width), m.line, shown);
    y += row_h + (s.middle_label ? px(ticked_trackbar_height - trackbar_height) : 0);
    if (!s.low_label)
        return y;
    const int end = extent(small_, s.high).cx + px(2);
    p.put(s.low_label, from + px(4), y, track / (s.middle_label ? 3 : 2), m.small_line, shown);
    p.put(s.middle_label, from + track / 3, y, track - 2 * (track / 3), m.small_line, shown);
    p.put(s.high_label, from + track - end - px(4), y, end, m.small_line, shown);
    return y + m.small_line;
}

// Playback, in the body under the workspace: the separator, then the
// settings, to 12 under the last setting, as on macOS.
int Editor::lay_playback(Pass& p, const Measures& m) {
    const int left = m.left;
    const int line = m.line;
    const int small_line = m.small_line;
    const int button = m.button;
    const int form = m.form;
    const int content_left = m.content_left;
    const int content_wide = m.content_wide;
    const int gain_slot = m.gain_slot;
    const int mix_slot = m.mix_slot;
    int y = p.playback_top + px(12);
    if (p.placing)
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
        if (i == gain_mode_ || i == stereo_width_)
            continue; // In the Gain row, below, and in Reverb.
        if (s.list) {
            // EDGE-13: why the filter's delay is not reported, in a slot that
            // takes the place of the gap over Latency.
            if (delay_note_) {
                y -= px(10);
                p.put(delay_note_, content_left, y, content_wide, m.delay_slot);
                y += m.delay_slot + px(2);
            }
            // PLUG-119: Latency, one small quiet line at the foot. Its menu
            // stays as tall to click as the others; its words stand where
            // the sliders start.
            const int menu = quiet_menu_wide(s);
            const int menu_left = content_left - px(quiet_inset);
            p.put(s.label, left, y + (button - small_line) / 2, form, small_line);
            // A drop-down list's height includes its open list.
            p.put(s.control, menu_left, y, menu,
                  button + line * static_cast<int>(s.choices.size() + 1));
            // DIAG-28: the note ("Adds 21.3 ms; applies when the host next
            // starts the plug-in") wraps rather than being cut. PLUG-110:
            // in a slot as tall as its longest text.
            const int note_left = menu_left + menu + px(10);
            const int box_wide = extent(small_, wide(words::report_filter_delay)).cx + px(24);
            const int right = content_left + content_wide;
            const int note_wide = right - note_left - (report_delay_ ? box_wide + px(12) : 0);
            p.put(report_delay_, right - box_wide, y + (button - px(check_height)) / 2, box_wide,
                  px(check_height));
            const int note_h =
                std::max(small_line, tallest(small_, latency_note_texts(), note_wide));
            p.put(s.value, note_left, y + (button - small_line) / 2, note_wide, note_h);
            y += std::max(button, (button - small_line) / 2 + note_h) + px(8);
            continue;
        }
        // PLUG-50: Gain mode's list leads the Gain row.
        const Setting* mode = i + 1 == gain_mode_ ? &settings_[gain_mode_] : nullptr;
        const int lead = mode ? menu_wide(*mode) + px(8) : 0;
        const int row_h = std::max({px(trackbar_height), px(box_height), mode ? button : 0});
        p.put(s.label, left, y + (row_h - line) / 2, form, line);
        if (mode) {
            p.put(mode->label, 0, 0, 0, 0, false);
            p.put(mode->control, content_left, y + (row_h - button) / 2, lead - px(8),
                  button + line * static_cast<int>(mode->choices.size() + 1));
        }
        y = lay_slider(p, m, s, content_left + lead, content_wide - lead, y, row_h, true);
        if (mode) {
            // What the box cannot say in Estimated or Clip-safe, none
            // while the mode is pending, in its slot.
            p.put(mode->value, content_left, y + px(4), content_wide, gain_slot);
            y += gain_slot + px(4);
        }
        if (i == mix_) {
            p.put(mix_note_, content_left, y + px(4), content_wide, mix_slot);
            y += mix_slot + px(4);
        }
        y += px(12);
    }
    return y;
}

void Editor::repaint() {
    for (HWND window : {hwnd_, body_view_, body_sheet_, workspace_view_, workspace_sheet_})
        if (window)
            InvalidateRect(window, nullptr, TRUE);
}

void Editor::relayout() {
    if (!hwnd_)
        return;
    arrange(true);
    show_greyed_tips();
    repaint();
}

int Editor::workspace_width() const {
    const int bar = GetSystemMetricsForDpi(SM_CXVSCROLL, static_cast<UINT>(px(96)));
    return full_width() - std::max(0, bar + px(2) - px(margin));
}

void Editor::scroll_pane(HWND view, int to) {
    if (!view || (view != workspace_view_ && view != body_view_))
        return;
    int& at = view == workspace_view_ ? workspace_scroll_ : body_scroll_;
    RECT room;
    GetClientRect(view, &room);
    const int content = view == workspace_view_ ? workspace_content_ : body_content_;
    to = std::clamp(to, 0, std::max(content - static_cast<int>(room.bottom), 0));
    if (to == at)
        return;
    at = to;
    place_sheet(view);
}

// The pane's sheet moved to where the pane is scrolled to, and its scroll
// bars with it: the controls and what the sheet paints move together, and
// nothing is laid out again.
void Editor::place_sheet(HWND view) {
    const bool body = view == body_view_;
    const HWND sheet = body ? body_sheet_ : workspace_sheet_;
    if (!sheet)
        return;
    SetWindowPos(sheet, nullptr, body ? -body_hscroll_ : 0,
                 body ? -body_scroll_ : -workspace_scroll_, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    SetScrollPos(view, SB_VERT, body ? body_scroll_ : workspace_scroll_, TRUE);
    if (!body)
        show_cues();
    if (body)
        SetScrollPos(view, SB_HORZ, body_hscroll_, TRUE);
}

// PLUG-110: a control that takes the focus (Tab, a click, a screen
// reader) is brought into view in each pane that holds it.
void Editor::reveal(HWND control) {
    if (restoring_)
        return;
    outputs_.reveal(control); // EDGE-20: Speakers' list scrolls first.
    RECT r;
    GetWindowRect(control, &r);
    reveal_area(control, r);
}

void Editor::reveal_start(HWND control) {
    if (!hwnd_ || !IsWindowVisible(control))
        return;
    RECT r;
    GetWindowRect(control, &r);
    r.bottom = std::min<LONG>(r.bottom, r.top + 3 * extent(small_, L"Xg").cy);
    reveal_area(control, r);
}

// Rounded down, as the plot between the two is.
int Editor::cue_height() const {
    return std::max(static_cast<int>((laid_ ? laid_->fade : more_fade) * scale_), 1);
}

// Over the workspace's edges, under its scroll bar's side: each while there
// is more beyond that edge.
void Editor::show_cues() {
    RECT room;
    GetClientRect(workspace_view_, &room);
    RECT at = room;
    MapWindowPoints(workspace_view_, body_sheet_, reinterpret_cast<POINT*>(&at), 2);
    const int wide = room.right, line = std::max(px(1), 1);
    for (const bool above : {true, false}) {
        HWND& cue = cues_[above ? 0 : 1];
        const bool more =
            above ? workspace_scroll_ > 0 : workspace_scroll_ + room.bottom < workspace_content_;
        if (!more || wide <= 0 || room.bottom < 3) {
            if (cue)
                ShowWindow(cue, SW_HIDE);
            continue;
        }
        const int id = above ? win::more_above : win::more_below;
        const int high = std::min<int>(cue_height(), room.bottom / 3);
        const auto place = [&](int h) {
            SetWindowPos(cue, HWND_TOP, at.left, above ? at.top : at.bottom - h, wide, h,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
        };
        const auto create = [&](DWORD extended) {
            const DWORD fill = contrast_ ? SS_BLACKRECT : SS_GRAYRECT; // A plain line's.
            return CreateWindowExW(extended, L"STATIC", L"", WS_CHILD | WS_CLIPSIBLINGS | fill, 0,
                                   0, 0, 0, body_sheet_,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), own_module(),
                                   nullptr);
        };
        // A child window can be see-through only where the host's program
        // says it knows Windows 8 or newer; elsewhere the line stands.
        if (!cue && !plain_cues_) {
            cue = create(WS_EX_LAYERED | WS_EX_TRANSPARENT);
            plain_cues_ = !cue;
        }
        if (cue && !plain_cues_) {
            if (draw_cue(cue, wide, high, above)) {
                place(high);
                continue;
            }
            DestroyWindow(cue);
            cue = nullptr;
            plain_cues_ = true;
        }
        if (!cue) {
            cue = create(0);
            // What the workspace paints must leave the line alone.
            SetWindowLongPtrW(workspace_view_, GWL_STYLE,
                              GetWindowLongPtrW(workspace_view_, GWL_STYLE) | WS_CLIPSIBLINGS);
        }
        if (cue)
            place(line);
    }
}

// Gives a see-through cue its picture: the window's colour, clear at the
// inner side and nearly solid at the edge, or in high contrast a line
// alone. False when Windows refuses it.
bool Editor::draw_cue(HWND cue, int wide, int high, bool above) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = wide;
    info.bmiHeader.biHeight = -high; // From the top.
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    const HBITMAP picture = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!picture)
        return false;
    const COLORREF colour = GetSysColor(contrast_ ? COLOR_WINDOWTEXT : COLOR_WINDOW);
    const int line = std::max(px(1), 1);
    auto* pixels = static_cast<std::uint32_t*>(bits);
    for (int y = 0; y < high; ++y) {
        const int from_edge = above ? y : high - 1 - y;
        const unsigned alpha = contrast_ ? (from_edge < line ? 255U : 0U)
                                         : static_cast<unsigned>(240 * (high - from_edge) / high);
        const auto part = [&](unsigned value) { return value * alpha / 255; };
        const std::uint32_t pixel = alpha << 24 | part(GetRValue(colour)) << 16 |
                                    part(GetGValue(colour)) << 8 | part(GetBValue(colour));
        std::fill_n(pixels + static_cast<std::ptrdiff_t>(y) * wide, wide, pixel);
    }
    const HDC dc = CreateCompatibleDC(nullptr);
    const auto old = SelectObject(dc, picture);
    SIZE size{wide, high};
    POINT from{0, 0};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    const bool drawn =
        UpdateLayeredWindow(cue, nullptr, nullptr, &size, dc, &from, 0, &blend, ULW_ALPHA) != FALSE;
    SelectObject(dc, old);
    DeleteDC(dc);
    DeleteObject(picture);
    return drawn;
}

// PLUG-119: Latency's menu, closed: its words and an arrow in the secondary
// text's colour on the window's own, and the focus ring. It is still the
// system's combo box, with its keyboard, its list and its place for screen
// readers. High contrast keeps the system's own look.
void Editor::paint_quiet_menu(HWND control, HDC dc) const {
    RECT all;
    GetClientRect(control, &all);
    FillRect(dc, &all, GetSysColorBrush(COLOR_WINDOW));
    const auto old_font = SelectObject(dc, small_);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, grey_);
    const std::wstring words = window_text(control);
    RECT text = all;
    text.left += px(quiet_inset);
    DrawTextW(dc, words.c_str(), static_cast<int>(words.size()), &text,
              DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    const int arrow = px(quiet_arrow), x = text.left + extent(small_, words).cx + px(6);
    const int middle = (all.top + all.bottom) / 2;
    const HPEN pen = CreatePen(PS_SOLID, std::max(px(1.2), 1), grey_);
    const auto old_pen = SelectObject(dc, pen);
    const std::array<POINT, 3> chevron{{{x, middle - arrow / 4},
                                        {x + arrow / 2, middle + arrow / 4},
                                        {x + 2 * (arrow / 2) + 1, middle - arrow / 4 - 1}}};
    Polyline(dc, chevron.data(), static_cast<int>(chevron.size()));
    SelectObject(dc, old_pen);
    DeleteObject(pen);
    SelectObject(dc, old_font);
    if (GetFocus() == control) {
        SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT)); // What the ring is drawn in.
        SetBkColor(dc, GetSysColor(COLOR_WINDOW));
        DrawFocusRect(dc, &all);
    }
}

void Editor::reveal_area(HWND control, RECT area) {
    for (HWND view : {workspace_view_, body_view_}) {
        if (!view || !IsChild(view, control))
            continue;
        RECT r = area, room;
        MapWindowPoints(nullptr, view, reinterpret_cast<POINT*>(&r), 2);
        GetClientRect(view, &room);
        const int at = view == workspace_view_ ? workspace_scroll_ : body_scroll_;
        // The plot stands clear of the cues at the edges, not only of the edges.
        const bool plot = control == r_.plot && view == workspace_view_;
        const int clear = plot ? cue_height() : px(4), edge = plot && at > 0 ? clear : 0;
        if (r.top < edge)
            scroll_pane(view, at + r.top - clear);
        else if (r.bottom > room.bottom - edge)
            scroll_pane(view, at + std::min<int>(r.bottom - room.bottom + clear, r.top - clear));
    }
}

HWND Editor::wheel_pane(HWND control) const {
    wchar_t name[32] = {};
    GetClassNameW(control, name, 32);
    const bool list = lstrcmpiW(name, WC_COMBOBOXW) == 0;
    if (!(list || lstrcmpiW(name, TRACKBAR_CLASSW) == 0) || GetFocus() == control ||
        (list && SendMessageW(control, CB_GETDROPPEDSTATE, 0, 0)))
        return nullptr;
    for (HWND parent = GetParent(control); parent; parent = GetParent(parent))
        if (parent == workspace_view_ || parent == body_view_)
            return parent;
    return nullptr;
}

bool Editor::tall_box(HWND control) const {
    return control && control == reference_;
}

namespace {
// A tall box's line height and where its text starts, in its own client
// coordinates.
std::pair<int, RECT> box_lines(HWND box) {
    const HDC dc = GetDC(box);
    const auto old = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(box, WM_GETFONT, 0, 0)));
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(box, dc);
    RECT format{};
    SendMessageW(box, EM_GETRECT, 0, reinterpret_cast<LPARAM>(&format));
    return {std::max<int>(metrics.tmHeight, 1), format};
}
} // namespace

RECT Editor::caret_line(HWND box, bool forward) const {
    DWORD from = 0, to = 0;
    SendMessageW(box, EM_GETSEL, reinterpret_cast<WPARAM>(&from), reinterpret_cast<LPARAM>(&to));
    const bool selection_end = forward && (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const auto line = SendMessageW(box, EM_LINEFROMCHAR, selection_end ? to : from, 0) -
                      SendMessageW(box, EM_GETFIRSTVISIBLELINE, 0, 0);
    const auto [high, format] = box_lines(box);
    const int top = format.top + static_cast<int>(line) * high;
    RECT area{format.left, top, format.left + 1, top + high};
    MapWindowPoints(box, nullptr, reinterpret_cast<POINT*>(&area), 2);
    return area;
}

// A page of the pane that holds `control`, a line kept from the last.
void Editor::page(HWND control, bool down) {
    for (HWND view : {workspace_view_, body_view_}) {
        if (!view || !IsChild(view, control))
            continue;
        RECT room;
        GetClientRect(view, &room);
        const int step = std::max<int>(room.bottom - line_height(), line_height());
        const int at = view == workspace_view_ ? workspace_scroll_ : body_scroll_;
        const int content = view == workspace_view_ ? workspace_content_ : body_content_;
        if (content > room.bottom) { // The innermost pane that scrolls.
            scroll_pane(view, at + (down ? step : -step));
            // The caret to the first of the box's lines the pane shows.
            const auto [high, format] = box_lines(control);
            POINT text{0, format.top};
            MapWindowPoints(control, view, &text, 1);
            const auto lines = SendMessageW(control, EM_GETLINECOUNT, 0, 0);
            const auto first =
                std::clamp<LRESULT>(SendMessageW(control, EM_GETFIRSTVISIBLELINE, 0, 0) +
                                        (text.y < 0 ? (-text.y + high - 1) / high : 0),
                                    0, std::max<LRESULT>(lines - 1, 0));
            const auto at_line = SendMessageW(control, EM_LINEINDEX, first, 0);
            if (at_line >= 0)
                SendMessageW(control, EM_SETSEL, at_line, at_line);
            return;
        }
    }
}

// The host's size for the view, which the window takes and lays itself out
// for (PLUG-110): the layout's width is the size's, from 560 units; a size
// the host passed to checkSizeConstraint() first is the user's, remembered
// when the window closes. Nothing the window shows changes its size.
tresult PLUGIN_API Editor::onSize(ViewRect* size) try {
    const ViewRect had = rect;
    const tresult result = EditorView::onSize(size);
    if (!size || size->getWidth() <= 0 || size->getHeight() <= 0)
        return result;
    // Checked first, and not the size the view has: some hosts check the
    // opening size as they open the window (as on macOS).
    const bool user = size->getWidth() == checked_.getWidth() &&
                      size->getHeight() == checked_.getHeight() &&
                      (size->getWidth() != had.getWidth() || size->getHeight() != had.getHeight());
    if (user) {
        user_width_ = size->getWidth() / scale_;
        user_height_ = size->getHeight() / scale_;
        sized_ = true;
    }
    const double wide = window_width(size->getWidth() / scale_);
    const bool widened = wide != width_;
    width_ = wide;
    height_ = size->getHeight() / scale_;
    if (!hwnd_)
        return result;
    RECT own;
    GetClientRect(hwnd_, &own);
    if (!widened && own.right == size->getWidth() && own.bottom == size->getHeight())
        return result;
    if (widened)
        size_routing_columns(); // EDGE-2: the outputs' columns share the width.
    SetWindowPos(hwnd_, nullptr, 0, 0, size->getWidth(), size->getHeight(),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    show_workspaces();
    return result;
} catch (...) { // ROBUST-21: out of memory laying the window out.
    return kInternalError;
}

// EDGE-2: while the user drags the window's edge, the host asks what size
// it may take: a width from 560 units, and at least the least height
// there (PLUG-110: from the controls, never from what they show).
tresult PLUGIN_API Editor::checkSizeConstraint(ViewRect* size) try {
    if (!size)
        return kInvalidArgument;
    const double wide = window_width(size->getWidth() / scale_);
    size->right = size->left + px(wide);
    size->bottom = size->top + std::max(size->getHeight(), least_pixels(wide));
    if (!attaching_) // The opening size attached() asks for is not the user's.
        checked_ = *size;
    return kResultTrue;
} catch (...) { // ROBUST-21: out of memory measuring the window.
    return kInternalError;
}

int Editor::least_pixels(double wide) {
    struct Kept {
        Editor& e;
        double width = e.width_;
        ~Kept() {
            e.width_ = width;
        }
    } kept{*this};
    width_ = wide;
    return arrange(false);
}

Examples Editor::examples_found() const {
    return try_entries(examples_).empty() ? Examples::missing : Examples::listed;
}

WindowContent Editor::read_content() {
    const auto report = controller ? owner().report() : std::nullopt;
    return window_content(report ? &*report : nullptr, true, examples_found());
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
        show_response();
        return;
    }
    // PLUG-94: the examples named only when the menu lists them, and a
    // bundled example neither watched nor reloaded.
    const WindowContent c = window_content(report ? &*report : nullptr, true, examples_found());
    // Enable first: a disabled watch drops the loader's stamps, and every
    // attach starts disabled (forget_controls).
    watch_.enable(hwnd_ && watching_);
    watch_.follow(c.filter_path, c.filter_files, c.filter_watched, c.filter_stamps, examples_);
    EnableWindow(log_, !c.log_path.empty());
    // The settings once a refresh (PLUG-73): show() reads them for new
    // content, once content_ holds it (the Latency row's note uses the rate).
    if (shown_ && *shown_ == c)
        read_settings();
    else
        show(c);
    // A failed refresh must retry follow() before any pending reload.
    read_ = std::move(report);
    show_response();
}

// EDGE-2 step 7: Response, while it is shown: the processor's analysis of
// its filter with the report and the settings. The window is laid out again
// only when what Response shows has changed.
void Editor::show_response() {
    if (!hwnd_ || !shown().shows(Workspace::response))
        return;
    answer_ = controller ? owner().response() : ResponseAnalysis::Answer{};
    response_source_ = response_source(answer_, read_ ? &*read_ : nullptr, plain(gain_id),
                                       plain(gain_mode_id), plain(mix_id));
    // EDGE-2: with Speakers beside it, a new filter shows the row selected
    // there, from an Input that reaches it.
    if (shown().beside)
        response_input_ = input_reaching(response_source_, response_input_, response_output_);
    if (apply_response() && !arrange_held_)
        relayout();
}

// The view until the user chooses one: Frequency for a short filter, Decay
// for a long one (default_view()).
ResponseChoices Editor::response_choices() const {
    ResponseChoices c;
    c.view = preferences_.view ? *preferences_.view
             : response_source_.response && response_source_.state == ResponseAnalysis::State::ready
                 ? default_view(*response_source_.response)
                 : ResponseView::frequency;
    c.input = response_input_;
    c.output = response_output_;
    c.preferences = preferences_;
    return c;
}

// Sets Response's controls from the content; returns whether it changed.
bool Editor::apply_response() {
    response_ = response_content(response_source_, response_choices());
    // Plot options, Show Cursor and the disclosures change no content.
    if (response_shown_ && *response_shown_ == response_ && preferences_shown_ == preferences_)
        return false;
    preferences_shown_ = preferences_;
    const auto before = response_shown_;
    response_shown_ = response_;
    const auto& c = response_;
    if (!plot_options_shown(c))
        clear_copied(r_.copied);
    const bool routing = c.message.empty() && c.view == ResponseView::routing;
    const auto choose_item = [](HWND combo, std::ptrdiff_t i) {
        if (combo && SendMessageW(combo, CB_GETCURSEL, 0, 0) != i)
            SendMessageW(combo, CB_SETCURSEL, static_cast<WPARAM>(i), 0);
    };
    choose_item(r_.view, std::ranges::find(response_views, c.view) - response_views.begin());
    // What the chosen view is for, as the Mac menu's items say it.
    set_tip(r_.view, wide(response_view_help(c.view)));
    screen_readers_.describe(r_.view, wide(response_view_help(c.view)));
    if (!before || before->inputs != c.inputs) {
        SendMessageW(r_.input, CB_RESETCONTENT, 0, 0);
        for (const auto& i : c.inputs)
            SendMessageW(r_.input, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(i).c_str()));
    }
    choose_item(r_.input, std::ranges::find(c.input_numbers, c.input) - c.input_numbers.begin());
    set_radio(r_.start, preferences_.impulse == ImpulseScale::start);
    set_radio(r_.whole, preferences_.impulse == ImpulseScale::whole);
    SendMessageW(r_.bands, BM_SETCHECK, preferences_.bands ? BST_CHECKED : BST_UNCHECKED, 0);
    if (!before || before->legend != c.legend) {
        if (!before || !same_speakers(before->legend, c.legend))
            make_legend();
        show_legend();
    }
    plot_.show(c);
    plot_.set_cursor_wanted(preferences_.cursor);
    screen_readers_.name(r_.plot, wide(c.message.empty() ? c.accessible_name : c.message));
    // PLUG-119: what the plot shows, which the first view leaves out while it
    // is what is heard, then its keys.
    const std::string shows = c.message.empty() ? caption_text(c) : "";
    screen_readers_.describe(r_.plot, wide(shows + (shows.empty() ? "" : "\n") + plot_help));
    if (routing && (!before || before->routing != c.routing))
        show_routing();
    set_text(r_.caption, crlf(wide(c.heard)));
    set_text(r_.headline, crlf(wide(routing ? c.summary : c.finding.headline)));
    set_text(r_.try_line, c.finding.try_line.empty()
                              ? std::wstring()
                              : wide(std::string(words::try_label) + " " + c.finding.try_line));
    set_text(r_.advisory,
             c.finding.advisory.empty() ? std::wstring() : L"\u26A0 " + wide(c.finding.advisory));
    set_text(r_.more, response_more(c));
    set_text(r_.more_toggle, wide(c.finding.more_title));
    SendMessageW(r_.more_toggle, BM_SETCHECK, more_open_ ? BST_CHECKED : BST_UNCHECKED, 0);
    set_text(r_.decay, response_decay(c));
    SendMessageW(r_.decay_toggle, BM_SETCHECK,
                 preferences_.decay_times ? BST_CHECKED : BST_UNCHECKED, 0);
    for (HWND control : {r_.caption, r_.headline, r_.more, r_.decay})
        set_tip(control, window_text(control));
    show_cursor_line();
    return true;
}

// The legend's radio buttons, one for each output the input reaches, in
// Tab order after the bar's (each made after the last).
void Editor::make_legend() {
    for (HWND button : r_.legend) {
        drop_tip(button);
        DestroyWindow(button);
    }
    r_.legend.clear();
    for (std::size_t k = 0; k < response_.legend.size(); ++k) {
        const auto& e = response_.legend[k];
        making_ = workspace_sheet_;
        HWND b = make(L"BUTTON", legend_title(e), WS_TABSTOP | BS_RADIOBUTTON,
                      win::response_legend_first + static_cast<int>(k));
        making_ = nullptr;
        if (!b)
            continue;
        SendMessageW(b, WM_SETFONT, reinterpret_cast<WPARAM>(small_), FALSE);
        // After Plot options in Tab order, before the plot.
        SetWindowPos(b, r_.legend.empty() ? r_.options : r_.legend.back(), 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        add_tip(b,
                L"Selects this speaker: its curve is drawn heavier and the finding is about it.");
        r_.legend.push_back(b);
    }
}

// The buttons' titles, and which is selected.
void Editor::show_legend() {
    for (HWND button : r_.legend) {
        const auto& e = response_.legend[static_cast<std::size_t>(GetDlgCtrlID(button) -
                                                                  win::response_legend_first)];
        set_text(button, legend_title(e));
        set_radio(button, e.selected);
    }
}

// The Routing view's table: a column for the inputs, then one for each
// output; a cell's whole text is its tooltip when cut short.
// The Routing table's first column, which names the inputs, in units.
constexpr int routing_input_wide = 50;

// Each output's column of the Routing table: the width the window has,
// shared out, so a resized window widens or narrows them.
int Editor::routing_column_wide() const {
    const auto columns = std::max(1, static_cast<int>(response_.routing.columns.size()));
    return std::max(px(90), (response_width() - px(60)) / columns);
}

void Editor::size_routing_columns() {
    if (!r_.routing)
        return;
    const int column_wide = routing_column_wide();
    SendMessageW(r_.routing, LVM_SETCOLUMNWIDTH, 0, MAKELPARAM(px(routing_input_wide), 0));
    for (std::size_t i = 0; i < response_.routing.columns.size(); ++i)
        SendMessageW(r_.routing, LVM_SETCOLUMNWIDTH, static_cast<WPARAM>(i + 1),
                     MAKELPARAM(column_wide - px(8), 0));
}

void Editor::show_routing() {
    if (!r_.routing)
        return;
    SendMessageW(r_.routing, LVM_DELETEALLITEMS, 0, 0);
    while (SendMessageW(r_.routing, LVM_DELETECOLUMN, 0, 0))
        ;
    const auto& t = response_.routing;
    const int column_wide = routing_column_wide();
    const auto add_column = [&](int i, const std::wstring& title, int w) {
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        std::wstring text = title;
        column.pszText = text.data();
        column.cx = w;
        column.iSubItem = i;
        SendMessageW(r_.routing, LVM_INSERTCOLUMNW, static_cast<WPARAM>(i),
                     reinterpret_cast<LPARAM>(&column));
    };
    add_column(0, L"", px(routing_input_wide));
    for (std::size_t i = 0; i < t.columns.size(); ++i)
        add_column(static_cast<int>(i + 1), wide(t.columns[i]), column_wide - px(8));
    for (std::size_t r = 0; r < t.rows.size(); ++r) {
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = static_cast<int>(r);
        std::wstring row = wide(t.rows[r]);
        item.pszText = row.data();
        SendMessageW(r_.routing, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item));
        for (std::size_t i = 0; i < t.cells[r].size(); ++i) {
            std::wstring cell = t.cells[r][i].empty() ? L"\u2014" : wide(t.cells[r][i]);
            LVITEMW sub{};
            sub.iSubItem = static_cast<int>(i + 1);
            sub.pszText = cell.data();
            SendMessageW(r_.routing, LVM_SETITEMTEXTW, r, reinterpret_cast<LPARAM>(&sub));
        }
    }
    screen_readers_.describe(r_.routing, wide(response_.summary));
}

// EDGE-19.
void Editor::show_steps() {
    const auto steps = step_controls(content_);
    for (const auto& [button, help] :
         {std::pair{previous_, &steps.previous_help}, {next_, &steps.next_help}}) {
        enable(button, steps.enabled);
        set_tip(button, wide(*help));
        screen_readers_.describe(button, wide(*help));
    }
    steps_help_ = steps.enabled ? std::wstring() : wide(steps.next_help);
}

void Editor::place_steps_tip() {
    if (!tips_)
        return;
    TOOLINFOW info{};
    info.cbSize = sizeof info;
    info.hwnd = hwnd_;
    info.uId = win::previous_step;
    info.rect = steps_help_.empty() ? RECT{} : steps_box_;
    info.lpszText = steps_help_.data();
    SendMessageW(tips_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&info));
    SendMessageW(tips_, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&info));
}

// Its tick has a column of its own, drawn first though it is the last, so
// that a row's name is its file's.
void Editor::show_list() {
    if (!list_)
        return;
    set_text(list_line_, wide(list_note(content_)));
    if (content_.list == list_shown_)
        return;
    list_shown_ = content_.list;
    if (!SendMessageW(list_, LVM_GETCOLUMNWIDTH, 0, 0)) {
        for (int i = 0; i <= static_cast<int>(words::list_columns.size()); ++i) {
            const auto n = static_cast<std::size_t>(i);
            std::wstring title =
                n < words::list_columns.size() ? wide(words::list_columns[n]) : std::wstring();
            LVCOLUMNW column{};
            column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            column.pszText = title.data();
            column.cx = px(60);
            column.iSubItem = i;
            SendMessageW(list_, LVM_INSERTCOLUMNW, n, reinterpret_cast<LPARAM>(&column));
        }
        std::array<int, 5> order{4, 0, 1, 2, 3};
        SendMessageW(list_, LVM_SETCOLUMNORDERARRAY, order.size(),
                     reinterpret_cast<LPARAM>(order.data()));
    }
    SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
    SendMessageW(list_, LVM_DELETEALLITEMS, 0, 0);
    std::string spoken;
    for (std::size_t r = 0; r < list_shown_.size(); ++r) {
        const auto& row = list_shown_[r];
        std::array<std::wstring, 5> cells{wide(row.file), wide(row.rate), wide(row.channels),
                                          wide(row.length), row.plays ? L"\u2713" : L""};
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = static_cast<int>(r);
        item.pszText = cells[0].data();
        SendMessageW(list_, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item));
        for (std::size_t i = 1; i < cells.size(); ++i) {
            LVITEMW sub{};
            sub.iSubItem = static_cast<int>(i);
            sub.pszText = cells[i].data();
            SendMessageW(list_, LVM_SETITEMTEXTW, r, reinterpret_cast<LPARAM>(&sub));
        }
        if (row.plays)
            spoken = row.file + " plays now.";
    }
    SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list_, nullptr, TRUE);
    screen_readers_.describe(list_, wide(spoken));
}

// The columns after the file's as wide as what they hold, and the file's the
// rest.
void Editor::size_list_columns() {
    RECT inside;
    GetClientRect(list_, &inside);
    int rest = inside.right;
    const auto set = [&](std::size_t column, int width) {
        if (SendMessageW(list_, LVM_GETCOLUMNWIDTH, column, 0) != width)
            SendMessageW(list_, LVM_SETCOLUMNWIDTH, column, MAKELPARAM(width, 0));
        rest -= width;
    };
    for (std::size_t i = 1; i < words::list_columns.size(); ++i) {
        int width = extent(body_, wide(words::list_columns[i])).cx;
        for (const auto& row : list_shown_)
            width = std::max(width, extent(strong_, wide(i == 1   ? row.rate
                                                         : i == 2 ? row.channels
                                                                  : row.length))
                                        .cx);
        set(i, width + px(20));
    }
    set(words::list_columns.size(), extent(strong_, L"\u2713").cx + px(12));
    set(0, std::max(rest, px(80)));
}

// All its rows, as the workspace scrolls.
int Editor::list_high() const {
    const auto header = reinterpret_cast<HWND>(SendMessageW(list_, LVM_GETHEADER, 0, 0));
    RECT inside{0, 0, px(1000), px(1000)};
    WINDOWPOS place{};
    HDLAYOUT layout{&inside, &place};
    SendMessageW(header, HDM_LAYOUT, 0, reinterpret_cast<LPARAM>(&layout));
    RECT row{LVIR_BOUNDS, 0, 0, 0};
    SendMessageW(list_, LVM_GETITEMRECT, 0, reinterpret_cast<LPARAM>(&row));
    return place.cy + static_cast<int>(list_shown_.size()) * (row.bottom - row.top) +
           2 * GetSystemMetrics(SM_CYBORDER);
}

// The entry that plays, in bold on a faint highlight; the tick says it too.
LRESULT Editor::draw_list(NMLVCUSTOMDRAW& draw) const {
    if (draw.nmcd.dwDrawStage == CDDS_PREPAINT)
        return CDRF_NOTIFYITEMDRAW;
    if (draw.nmcd.dwDrawStage != CDDS_ITEMPREPAINT || draw.nmcd.dwItemSpec >= list_shown_.size() ||
        !list_shown_[draw.nmcd.dwItemSpec].plays)
        return CDRF_DODEFAULT;
    SelectObject(draw.nmcd.hdc, strong_);
    if (!contrast_)
        draw.clrTextBk = blend(GetSysColor(COLOR_HIGHLIGHT), GetSysColor(COLOR_WINDOW), 0.12);
    return CDRF_NEWFONT;
}

// The cursor's line under the plot, and the plot's value for screen
// readers: the summary, after the cursor's line while the cursor shows.
// Said as it changes while the plot has the focus (the keyboard).
void Editor::show_cursor_line() {
    const bool shown = plot_.cursor_shown() && response_.view != ResponseView::routing;
    const std::wstring line = shown ? wide(cursor_text(response_, plot_.cursor())) : std::wstring();
    const std::wstring summary = crlf(wide(response_.summary));
    screen_readers_.value(r_.plot, line.empty() ? summary : line + L"\r\n" + summary);
    if (window_text(r_.cursor) != line) {
        set_text(r_.cursor, line);
        set_tip(r_.cursor, line);
        if (plot_.focused() && !line.empty())
            screen_readers_.announce(r_.cursor, line);
    }
    // The line comes and goes with the cursor, in the room kept for it.
    if (hwnd_ && IsWindowVisible(r_.cursor) != (shown ? TRUE : FALSE) && !arrange_held_) {
        relayout();
    }
}

// A choice the user made: remembered (the view, the options) and shown,
// the window laid out again for it.
void Editor::response_chosen(bool remember) {
    if (remember)
        if (const auto file = response_preferences_path(); !file.empty())
            write_response_preferences(file, with_remembered_size(file, preferences_));
    apply_response();
    if (shown().beside)
        show_outputs();
    relayout();
}

// EDGE-2: beside Response, Speakers shows the speaker Response does. An Input
// chosen that does not reach the one selected shows another.
void Editor::follow_response() {
    if (response_.legend.empty() || response_.output == response_output_)
        return;
    response_output_ = response_.output;
    show_outputs();
}

// What the user does in Response; false for another control's command.
bool Editor::response_command(int id, int code, HWND control) {
    if (id >= win::plot_smoothing_first && id <= win::plot_difference) {
        if (code == BN_CLICKED)
            plot_command(id);
        return true;
    }
    if (!control)
        return false;
    const auto chosen = [&] { return SendMessageW(control, CB_GETCURSEL, 0, 0); };
    const bool picked = code == CBN_SELENDOK ||
                        (code == CBN_SELCHANGE && !SendMessageW(control, CB_GETDROPPEDSTATE, 0, 0));
    const auto ticked = [&] { return SendMessageW(control, BM_GETCHECK, 0, 0) == BST_CHECKED; };
    if (id >= win::response_legend_first &&
        id < win::response_legend_first + static_cast<int>(response_.legend.size())) {
        if (code == BN_CLICKED) {
            response_output_ =
                response_.legend[static_cast<std::size_t>(id - win::response_legend_first)].output;
            response_chosen(false);
        }
        return true;
    }
    switch (id) {
    case win::response_view:
        if (picked && chosen() >= 0 && static_cast<std::size_t>(chosen()) < response_views.size()) {
            preferences_.view = response_views[static_cast<std::size_t>(chosen())];
            response_chosen(true);
        }
        return true;
    case win::response_input:
        if (picked && chosen() >= 0 &&
            static_cast<std::size_t>(chosen()) < response_.input_numbers.size()) {
            response_input_ = response_.input_numbers[static_cast<std::size_t>(chosen())];
            response_chosen(false);
            if (shown().beside)
                follow_response();
        }
        return true;
    default:
        break;
    }
    if (code != BN_CLICKED)
        return id >= win::response_view_label && id <= win::response_decay;
    switch (id) {
    case win::response_start:
    case win::response_whole:
        preferences_.impulse =
            id == win::response_whole ? ImpulseScale::whole : ImpulseScale::start;
        response_chosen(true);
        return true;
    case win::response_bands:
        preferences_.bands = ticked();
        response_chosen(true);
        return true;
    case win::response_options:
        plot_options_menu();
        return true;
    // PLUG-119: opening a disclosure scrolls its first lines into view.
    case win::response_more_toggle:
        more_open_ = ticked();
        response_chosen(false);
        if (more_open_)
            reveal_start(r_.more);
        return true;
    case win::response_decay_toggle:
        preferences_.decay_times = ticked();
        response_chosen(true);
        if (preferences_.decay_times)
            reveal_start(r_.decay);
        return true;
    default:
        break;
    }
    return false; // A label, which ends typing in a box (command()).
}

// PLUG-111: Plot options' menu, under its button: Plot shows' and
// Smoothing's submenus (named with what is chosen), Show Cursor, Show Paths,
// then Copy Data; an item that does not apply to the view is greyed
// (plot_menu()).
void Editor::plot_options_menu() {
    MenuGuard menu{CreatePopupMenu()};
    if (!menu.handle)
        return;
    for (const auto& item : plot_menu(response_, preferences_)) {
        const UINT state = (item.enabled ? 0 : MF_GRAYED) | (item.ticked ? MF_CHECKED : 0);
        // A submenu of `names`, the `chosen` one marked, from command `first`.
        const auto submenu = [&](UINT first, const std::vector<const char*>& names, UINT chosen) {
            MenuGuard sub{CreatePopupMenu()};
            if (!sub.handle)
                return;
            for (UINT i = 0; i < names.size(); ++i)
                AppendMenuW(sub.handle, MF_STRING, first + i, wide(names[i]).c_str());
            CheckMenuRadioItem(sub.handle, first, first + static_cast<UINT>(names.size()) - 1,
                               first + chosen, MF_BYCOMMAND);
            if (AppendMenuW(menu.handle, MF_POPUP | state, reinterpret_cast<UINT_PTR>(sub.handle),
                            wide(item.title).c_str()))
                sub.release();
        };
        switch (item.option) {
        case PlotOption::shows:
            submenu(win::plot_effective, {effective_response, filter_only},
                    preferences_.filter_only ? 1 : 0);
            break;
        case PlotOption::smoothing: {
            std::vector<const char*> names;
            for (const auto s : smoothings)
                names.push_back(smoothing_name(s));
            submenu(win::plot_smoothing_first, names,
                    static_cast<UINT>(std::ranges::find(smoothings, preferences_.smoothing) -
                                      smoothings.begin()));
            break;
        }
        case PlotOption::cursor:
            AppendMenuW(menu.handle, MF_STRING | state, win::plot_cursor, wide(item.title).c_str());
            break;
        case PlotOption::difference:
            AppendMenuW(menu.handle, MF_STRING | state, win::plot_difference,
                        wide(item.title).c_str());
            break;
        case PlotOption::paths:
            AppendMenuW(menu.handle, MF_STRING | state, win::plot_paths, wide(item.title).c_str());
            break;
        case PlotOption::copy:
            AppendMenuW(menu.handle, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu.handle, MF_STRING | state, win::plot_copy, wide(item.title).c_str());
            break;
        }
    }
    struct RefGuard {
        Editor& editor;
        explicit RefGuard(Editor& e) : editor(e) {
            editor.addRef();
        }
        ~RefGuard() {
            editor.release();
        }
    } keep{*this}; // The menu runs a modal loop, as Choose Filter's does.
    const int chosen = drop_menu(menu.release(), r_.options);
    if (hwnd_ && chosen)
        plot_command(chosen);
}

// A Plot options command, chosen in the menu or sent as WM_COMMAND; one
// whose item is greyed in the view shown does nothing.
void Editor::plot_command(int id) {
    const auto items = plot_menu(response_, preferences_);
    const auto applies = [&](PlotOption option) {
        const auto at = std::ranges::find(items, option, &PlotMenuItem::option);
        return at != items.end() && at->enabled;
    };
    if (id >= win::plot_smoothing_first &&
        id < win::plot_smoothing_first + static_cast<int>(smoothings.size())) {
        if (!applies(PlotOption::smoothing))
            return;
        preferences_.smoothing =
            smoothings[static_cast<std::size_t>(id - win::plot_smoothing_first)];
    } else if ((id == win::plot_effective || id == win::plot_filter_only) &&
               applies(PlotOption::shows)) {
        preferences_.filter_only = id == win::plot_filter_only;
    } else if (id == win::plot_cursor && applies(PlotOption::cursor)) {
        preferences_.cursor = !preferences_.cursor;
    } else if (id == win::plot_difference && applies(PlotOption::difference)) {
        preferences_.difference = !preferences_.difference;
    } else if (id == win::plot_paths && applies(PlotOption::paths)) {
        preferences_.paths = !preferences_.paths;
    } else {
        if (id == win::plot_copy && applies(PlotOption::copy))
            copy_response_data();
        return;
    }
    response_chosen(true);
}

// Copy Data: the curves shown as tab-separated values, the mode first;
// Plot options keeps its title and accessible name, Copy Data's answer shows
// beside it for two seconds (PLUG-118), and screen readers are told, as
// VoiceOver is.
void Editor::copy_response_data() {
    const bool success =
        response_.message.empty() && win::copy_text(hwnd_, crlf(wide(copy_data(response_))));
    if (!success)
        MessageBeep(MB_OK);
    show_copied(r_.copied, r_.options, success);
    screen_readers_.announce(r_.options,
                             wide(success ? words::data_copied : words::data_not_copied), !success);
    SetTimer(hwnd_, win::data_copied_timer, static_cast<UINT>(copied_ms), nullptr);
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
    meters_read_ = controller ? owner().meters() : std::nullopt;
    late_blocks_.read(meters_read_, static_cast<double>(GetTickCount64()) / 1000);
    const auto c = meter_reader_.read(meters_read_);
    show_time(c.processing_time);
    meters_ = c;
    show_outputs();
    show_comparison();
    // Not before the first report, which show() lays out.
    if (shown_ && message_now() != message_shown_) {
        show_message(message_now(), true);
        relayout();
    }
}

std::optional<TopMessage> Editor::message_now() {
    if (auto message =
            outputs_message(top_message(content_), content_, shown().shows(Workspace::speakers)))
        return message;
    const bool larger =
        latency_ != SIZE_MAX &&
        std::lround(plain(latency_id)) + 1 < static_cast<long>(settings_[latency_].choices.size());
    return late_message(late_blocks_, larger);
}

// EDGE-20: Speakers from the report and the meters as they are now. The
// window is laid out again only when the outputs themselves change.
void Editor::show_outputs() {
    if (!hwnd_)
        return;
    const auto meters = meter_content();
    const auto c = outputs_content(content_, meters);
    const auto u = outputs_update(outputs_shown_, c);
    const bool same = outputs_shown_ == c;
    outputs_shown_ = c;
    const bool open = shown().shows(Workspace::speakers);
    const std::size_t row = selected_row(c, response_output_);
    if (open || u.lay_out)
        outputs_.show(c, row);
    show_adjust(row);
    show_line();
    if (!same) {
        // Samples over full scale: a warning sign before the summary, which
        // says how many in words too; the line under the Adjust box says
        // what to do.
        set_text(o_.summary, (c.over ? L"\u26A0 " : L"") + wide(c.summary));
        if (c.over)
            colours_[o_.summary] = warning_colour;
        else
            colours_.erase(o_.summary);
        set_tip(o_.summary, wide(meters.help));
        InvalidateRect(o_.summary, nullptr, TRUE);
        set_text(o_.input, (c.input_over ? L"\u26A0 " : L"") + wide(c.input));
        colours_[o_.input] = c.input_over ? warning_colour : grey_;
        set_tip(o_.input, c.input.empty() ? L"" : wide(c.input + "\n" + c.input_help));
        InvalidateRect(o_.input, nullptr, TRUE);
        set_text(beside_, wide(beside_title(c.named)));
        enable(o_.clear_solo, c.soloed);
        enable(o_.reset_all, c.adjusted);
    }
    // Asked for and refused, it changed nothing in the report, and the box
    // must not say what is not so.
    if (const WPARAM ticked = c.never_unfiltered ? BST_CHECKED : BST_UNCHECKED;
        static_cast<WPARAM>(SendMessageW(o_.never, BM_GETCHECK, 0, 0)) != ticked)
        SendMessageW(o_.never, BM_SETCHECK, ticked, 0);
    enable(o_.clear_peaks, meters.available);
    // The bar's buttons: Speakers', and Response's while it has none. Their
    // width allows for every name and mark, so nothing moves.
    const bool offered = shown().speakers_offered;
    const std::array tabs{offered ? SpeakersTab{workspace_name(Workspace::response, c.named), {}}
                                  : speakers_tab(content_, c, true),
                          speakers_tab(content_, c)};
    for (std::size_t i = 0; i < tabs.size(); ++i) {
        if (tabs[i] == tabs_shown_[i])
            continue;
        tabs_shown_[i] = tabs[i];
        const HWND button =
            workspace_buttons_[bar_index(i == 0 ? Workspace::response : Workspace::speakers)];
        set_text(button, wide(tabs[i].title));
        set_tip(button, wide(tabs[i].help));
        screen_readers_.describe(button, wide(tabs[i].help));
    }
    if (u.lay_out && !arrange_held_)
        relayout();
    // Said once as it happens, as a new problem is.
    if (u.announce)
        screen_readers_.announce(o_.summary, window_text(o_.summary));
}

// The Adjust box for the row selected. What is being typed stays, unless it
// was for an output that is no longer the one shown.
void Editor::show_adjust(std::size_t row) {
    // The output being typed for has gone: the next key must not be typed for
    // another.
    const auto drop_typing = [&] {
        if (HWND typed = std::exchange(outputs_typed_, nullptr); typed && GetFocus() == typed)
            SetFocus(hwnd_);
    };
    if (!outputs_shown_ || row >= outputs_shown_->rows.size()) {
        adjust_.reset();
        drop_typing();
        return;
    }
    const std::size_t output = outputs_shown_->rows[row].output;
    const auto a = adjust_content(content_, output, chosen_delay_unit());
    if (adjust_ && adjust_output_ != output) {
        drop_typing();
        forget_refusal();
    }
    const bool fresh = !adjust_ || adjust_output_ != output;
    if (!fresh && *adjust_ == a && !outputs_unwritten_)
        return;
    adjust_ = a;
    adjust_output_ = output;
    outputs_unwritten_ = false;
    set_text(o_.heading, wide(a.heading));
    setting_text_ = true;
    for (const auto& [box, text] :
         {std::pair{o_.name, &a.name}, {o_.trim, &a.trim}, {o_.delay, &a.delay}})
        if (box != outputs_typed_)
            set_text(box, wide(*text));
    setting_text_ = false;
    SendMessageW(o_.name, EM_SETCUEBANNER, TRUE,
                 reinterpret_cast<LPARAM>(wide(a.name_hint).c_str()));
    InvalidateRect(o_.name, nullptr, TRUE);
    set_text(o_.delay_other, wide(a.delay_other));
    const auto choose = [](HWND list, int item) {
        if (SendMessageW(list, CB_GETCURSEL, 0, 0) != item)
            SendMessageW(list, CB_SETCURSEL, static_cast<WPARAM>(item), 0);
    };
    choose(o_.polarity, a.inverted ? 1 : 0);
    choose(o_.delay_unit, chosen_delay_unit() == DelayUnit::samples ? 1 : 0);
    enable(o_.reset_one, a.adjusted);
    screen_readers_.name(o_.name, wide(a.name_label));
    screen_readers_.name(o_.trim, wide(a.trim_label + " (dB)"));
    screen_readers_.name(o_.delay, wide(a.delay_label));
    screen_readers_.name(o_.delay_unit, wide(a.delay_label + ", unit"));
    screen_readers_.name(o_.polarity, wide(a.polarity_label));
    screen_readers_.name(o_.reset_one, wide(a.reset_label));
}

// The line under it, in a slot of fixed height, its whole text its tooltip.
void Editor::show_line() {
    if (!outputs_shown_)
        return;
    const auto line = outputs_line(content_, *outputs_shown_, meters_read_, refused_);
    if (line == line_shown_)
        return;
    line_shown_ = line;
    set_text(o_.line, (line.warning ? L"\u26A0 " : L"") + wide(line.text));
    set_tip(o_.line, wide(line.help));
    colours_[o_.line] = line.warning ? warning_colour : grey_;
    InvalidateRect(o_.line, nullptr, TRUE);
}

// A control that is about to be greyed gives the focus on first: a disabled
// one would keep it and take no key, Tab included.
void Editor::enable(HWND control, bool on) {
    if (!control || (IsWindowEnabled(control) != FALSE) == on)
        return;
    if (!on && GetFocus() == control)
        if (HWND next = GetNextDlgTabItem(hwnd_, control, FALSE); next && next != control)
            SetFocus(next);
    EnableWindow(control, on);
}

// Sends an edit to the plug-in and shows what became of it: the settings as
// they are now, or beside the box why they stayed.
void Editor::send_output(const OutputEdit& edit) {
    const Held held{*this};
    auto why = controller ? owner().edit_outputs(edit) : Advice{};
    if (!hwnd_)
        return;
    const bool refused = !why.empty();
    if (refused)
        refused_ = std::move(why);
    else
        forget_refusal();
    refusal_kept_ = false;
    outputs_unwritten_ = true; // The controls go back to what is set.
    refresh();
    show_line();
    if (refused)
        say_refused();
}

// What was refused is said until the user does something else; the click
// that left the box, and so had it refused, is not that.
void Editor::forget_refusal() {
    if (!std::exchange(refusal_kept_, false))
        refused_ = {};
}

void Editor::say_refused() {
    show_line();
    if (refused_.empty())
        return;
    MessageBeep(MB_OK);
    screen_readers_.announce(o_.line, window_text(o_.line), true);
}

// Return, or leaving a box of the Adjust box with something typed in it.
void Editor::apply_output_box(HWND box) {
    if (!box || box != outputs_typed_ || !adjust_)
        return;
    outputs_typed_ = nullptr;
    const std::string text = utf8(window_text(box));
    const auto typed = box == o_.name   ? typed_name(adjust_output_, text)
                       : box == o_.trim ? typed_trim(adjust_output_, text)
                                        : typed_delay(adjust_output_, text, chosen_delay_unit(),
                                                      content_.sample_rate);
    if (typed.edit) {
        send_output(*typed.edit);
        return;
    }
    refused_ = typed.refused;
    refusal_kept_ = false;
    outputs_unwritten_ = true; // The value it had.
    show_outputs();
    if (refused_.empty())
        MessageBeep(MB_OK); // Not a number.
    else
        say_refused();
}

// A question before something that can make a speaker louder, in the
// system's own dialog with Cancel as its default. It runs a modal loop in
// which the host may remove this view, which closes it (stop_asking()).
void Editor::ask(const OutputQuestion& question) {
    const Held held{*this};
    if (!confirm(question.title, question.text, question.button))
        return;
    refresh(); // It waited for the answer.
    if (const auto now = question_now(question, content_); now == question)
        send_output(question.edit);
    else if (now)
        ask(*now);
}

bool Editor::confirm(const std::string& heading, const std::string& words,
                     const std::string& answer, const std::string& no) {
    const std::wstring yes = wide(answer), declines = wide(answer.empty() ? words::ok : no);
    const TASKDIALOG_BUTTON buttons[] = {{IDYES, yes.c_str()}, {IDCANCEL, declines.c_str()}};
    const bool own = !declines.empty();
    const std::span<const TASKDIALOG_BUTTON> all(buttons);
    return question(heading, words, all.subspan(yes.empty() ? 1 : 0, own && !yes.empty() ? 2 : 1),
                    own && !yes.empty() ? IDYES : IDCANCEL, own) == IDYES;
}

int Editor::question(const std::string& heading, const std::string& words,
                     std::span<const TASKDIALOG_BUTTON> buttons, int preset, bool declines) {
    if (!hwnd_)
        return 0;
    const std::wstring title = wide(heading), text = wide(words);
    TASKDIALOGCONFIG dialog{};
    dialog.cbSize = sizeof dialog;
    dialog.hwndParent = GetAncestor(hwnd_, GA_ROOT);
    dialog.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    if (!declines)
        dialog.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    dialog.pszWindowTitle = L"Convolver";
    dialog.pszMainInstruction = title.c_str();
    dialog.pszContent = text.c_str();
    dialog.pButtons = buttons.data();
    dialog.cButtons = static_cast<UINT>(buttons.size());
    dialog.nDefaultButton = preset;
    dialog.lpCallbackData = reinterpret_cast<LONG_PTR>(this);
    dialog.pfCallback = [](HWND window, UINT what, WPARAM, LPARAM, LONG_PTR data) -> HRESULT {
        auto& editor = *reinterpret_cast<Editor*>(data);
        if (what == TDN_CREATED) {
            editor.question_ = window;
            if (!editor.hwnd_)
                editor.stop_asking();
        } else if (what == TDN_DESTROYED) {
            editor.question_ = nullptr;
        }
        return S_OK;
    };
    const HWND asked = hwnd_;
    int chosen = 0;
    ++modal_;
    HRESULT result = E_FAIL;
    {
        Styles styles;
        result = TaskDialogIndirect(&dialog, &chosen, nullptr, nullptr);
    }
    --modal_;
    if (FAILED(result)) {
        log("Cannot ask \"" + heading + "\". Windows error " + hresult_text(result));
        MessageBeep(MB_OK);
        return 0;
    }
    return hwnd_ == asked ? chosen : 0;
}

void Editor::stop_asking() {
    if (question_)
        PostMessageW(question_, TDM_CLICK_BUTTON, IDCANCEL, 0);
    name_dialog_.close();
}

// `text` without its middle where it is wider than `wide`, so that a file's
// extension stays, as the name on the top line does.
std::wstring Editor::middle_cut(HFONT font, const std::wstring& text, int wide) const {
    if (extent(font, text).cx <= wide)
        return text;
    // The most letters that fit, half at either end, between pairs.
    const auto cut = [&](std::size_t keep) {
        std::size_t head = (keep + 1) / 2, tail = text.size() - keep / 2;
        if (head > 0 && IS_HIGH_SURROGATE(text[head - 1]))
            --head;
        if (tail < text.size() && IS_LOW_SURROGATE(text[tail]))
            ++tail;
        return text.substr(0, head) + L"\u2026" + text.substr(tail);
    };
    std::size_t fits = 0, over = text.size();
    while (over - fits > 1) {
        const auto half = (fits + over) / 2;
        (extent(font, cut(half)).cx <= wide ? fits : over) = half;
    }
    return cut(fits);
}

void Editor::show_comparison() {
    if (!hwnd_ || !shown_)
        return;
    auto now = comparison_content(content_, meters_read_ ? meters_read_->waiting : std::nullopt,
                                  content_.sample_rate);
    if (now == comparison_)
        return;
    const auto before = std::exchange(comparison_, std::move(now));
    const auto& c = comparison_;
    const auto placed = [](const ComparisonContent& of) {
        return std::tuple(of.shown, of.timing_shown, of.sides[0].plays, of.sides[1].plays,
                          of.versions, of.blind, of.compare_with.shown);
    };
    const bool began = c.blind && !before.blind, ended = before.blind && !c.blind;
    // A side whose filter now plays loses its button: the focus goes to the
    // other's, so a key pressed again switches back.
    std::optional<std::size_t> focus;
    for (std::size_t i = 0; i < 2; ++i)
        if (c.shown && c.sides[i].plays && GetFocus() == c_.play[i])
            focus = 1 - i;
    // A button that goes, or has nothing more to do in this round, gives it to
    // the next step.
    HWND next = nullptr;
    if (began && (GetFocus() == c_.start || GetFocus() == c_.levels || GetFocus() == c_.timing))
        next = c_.play[c.sides[0].plays ? 1 : 0];
    else if (ended && std::ranges::count(c_.rounds, GetFocus()))
        next = c.shown ? c_.start : choose_;
    else if ((before.compare_with.shown && !c.compare_with.shown && GetFocus() == c_.with) ||
             (before.versions && !c.versions && std::ranges::count(c_.keep, GetFocus())))
        next = c.shown ? c_.play[c.sides[0].plays ? 1 : 0] : choose_;
    else if (c.blind && !began)
        for (std::size_t i = 0; i < c_.rounds.size(); ++i)
            if (GetFocus() == c_.rounds[i] && !c.rounds[i].enabled)
                next = c_.rounds[i < 2 ? 2 : 0]; // An answer, then Again.
    write_comparison();
    if (placed(before) != placed(c) && !arrange_held_)
        relayout();
    if (focus) {
        ShowWindow(c_.play[*focus], SW_SHOWNA); // Before show()'s own layout.
        SetFocus(c_.play[*focus]);
    }
    if (next) {
        ShowWindow(next, SW_SHOWNA);
        SetFocus(next);
    }
    if (began || ended)
        return; // send_comparison() says it.
    for (std::size_t i = 0; i < 2; ++i)
        if (before.shown && c.shown && c.sides[i].plays && !before.sides[i].plays)
            screen_readers_.announce(c_.playing[i], wide(c.sides[i].spoken));
}

// What its controls show, the filters' names cut to the room they have.
void Editor::write_comparison() {
    const auto& c = comparison_;
    if (!c.shown)
        return;
    const auto question = wide(c.question);
    set_text(c_.question,
             extent(strong_, question).cx <= question_wide_ ? question : wide(c.short_question));
    const auto blind = [&](HWND control, const BlindButton& b) {
        set_text(control, wide(b.title));
        set_tip(control, crlf(wide(b.help)));
        screen_readers_.describe(control, wide(b.help));
        enable(control, b.enabled);
    };
    blind(c_.start, c.start);
    for (std::size_t i = 0; i < c_.rounds.size(); ++i)
        blind(c_.rounds[i], c.rounds[i]);
    screen_readers_.name(c_.with, wide(c.compare_with.spoken));
    screen_readers_.describe(c_.with, wide(c.compare_with.help));
    set_tip(c_.with, wide(c.compare_with.help));
    SendMessageW(c_.levels, BM_SETCHECK, c.match_levels ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(c_.timing, BM_SETCHECK, c.match_timing ? BST_CHECKED : BST_UNCHECKED, 0);
    enable(c_.timing, c.timing_enabled);
    set_tip(c_.timing, wide(c.timing_help));
    screen_readers_.describe(c_.timing, wide(c.timing_help));
    const int across = side_wide(full_width());
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& side = c.sides[i];
        const auto title = wide(side.title);
        if (side.plays) {
            set_text(c_.playing[i], middle_cut(strong_, title, across - px(16)));
            screen_readers_.name(c_.playing[i], wide(side.spoken));
        } else {
            set_text(c_.play[i], menu_words(middle_cut(body_, title, across - px(20))));
            screen_readers_.name(c_.play[i], wide(side.spoken));
            enable(c_.play[i], side.enabled);
        }
        set_text(c_.detail[i], wide(side.detail));
        for (HWND control : {c_.play[i], c_.playing[i], c_.detail[i]})
            set_tip(control, crlf(wide(side.help)));
        if (c.versions) {
            set_text(c_.keep[i], wide(c.keep[i].title));
            screen_readers_.name(c_.keep[i], wide(c.keep[i].spoken));
            screen_readers_.describe(c_.keep[i], wide(c.keep[i].help));
            enable(c_.keep[i], c.keep[i].enabled);
            set_tip(c_.keep[i], crlf(wide(c.keep[i].help)));
        }
    }
    show_greyed_tips();
}

// The line under it: what to know about the comparison, or the filter
// described, its taps in the tooltip as on macOS.
void Editor::show_description() {
    const auto words = description_text();
    set_text(description_, words);
    set_tip(description_, wide(comparison_note_.text().empty() ? content_.filter_taps
                                                               : comparison_note_.whole()));
    show_line_note();
}

// What the user did to the filters compared.
void Editor::send_comparison(const ComparisonEdit& edit) {
    using Kind = ComparisonEdit::Kind;
    const Held held{*this};
    edits_.close();
    // One of two versions is kept, by a button that then goes.
    const bool keeps = edit.kind == Kind::remove && comparison_.versions;
    const bool focused = keeps && std::ranges::count(c_.keep, GetFocus());
    if (edit.kind == Kind::remove || edit.kind == Kind::clear_matching)
        manual_note_.ending();
    const auto refused = controller ? owner().edit_comparison(edit) : Advice{};
    if (!hwnd_)
        return;
    comparison_note_.acted(refused);
    refresh();
    write_comparison(); // A box that was clicked and changed nothing.
    show_description();
    relayout(); // For its width.
    if (focused && !comparison_.shown)
        SetFocus(choose_); // Where Put Back and Reload are.
    if (!refused.empty())
        MessageBeep(MB_OK);
    if (const auto said = said_after(edit, refused, keeps, comparison_note_.whole()); !said.empty())
        screen_readers_.announce(description_, wide(said), true);
}

// What an item of the Choose Filter menu does (comparison_items()).
void Editor::choose_comparison(const ComparisonItem& item) {
    if (!item.enabled) {
        MessageBeep(MB_OK);
        return;
    }
    const Held held{*this};
    switch (item.does) {
    case ComparisonItem::Does::edit:
        send_comparison(item.edit);
        break;
    case ComparisonItem::Does::choose_file:
        choose_filter(true);
        break;
    case ComparisonItem::Does::ask_first:
        if (const auto question = clear_question(content_);
            confirm(question.title, question.text, question.button))
            send_comparison(item.edit);
        break;
    case ComparisonItem::Does::ask_name: {
        const HWND asked = hwnd_;
        win::TextDialog::Answer answer;
        ++modal_;
        {
            Styles styles;
            answer = name_dialog_.show(hwnd_, {.title = L"Convolver",
                                               .question = wide(name_question(item)),
                                               .help = wide(slot_name_help),
                                               .button = wide(slot_name_button),
                                               .text = wide(item.edit.name)});
        }
        --modal_;
        if (!answer.opened) {
            log("Cannot open the box for a filter's name. Windows error " +
                std::to_string(GetLastError()));
            MessageBeep(MB_OK);
        } else if (answer.text && hwnd_ == asked) {
            auto edit = item.edit;
            edit.name = typed_slot_name(utf8(*answer.text));
            if (edit != item.edit)
                send_comparison(edit);
        }
        break;
    }
    }
}

// Which of the other filters is beside the one that plays. It plays none.
void Editor::compare_with_menu() {
    if (!comparison_.compare_with.shown)
        return;
    // What the menu showed, whatever changes while it is open.
    const auto choices = comparison_.compare_with.choices;
    MenuGuard menu{CreatePopupMenu()};
    if (!menu.handle)
        return;
    for (std::size_t i = 0; i < choices.size(); ++i)
        AppendMenuW(menu.handle, MF_STRING | (choices[i].checked ? MF_CHECKED : 0u),
                    win::menu_with_first + i, menu_words(choices[i].title).c_str());
    const Held held{*this}; // The menu runs a modal loop, as Choose Filter's does.
    const int chosen = drop_menu(menu.release(), c_.with) - win::menu_with_first;
    if (hwnd_ && chosen >= 0 && static_cast<std::size_t>(chosen) < choices.size())
        send_comparison(choices[static_cast<std::size_t>(chosen)].edit);
}

// Start Blind Test, which first offers to match the levels.
void Editor::start_blind() {
    if (!comparison_.shown || comparison_.blind || !comparison_.start.enabled)
        return;
    const Held held{*this};
    ComparisonEdit edit{
        .kind = ComparisonEdit::Kind::blind_start, .on = true, .filters = comparison_.filters};
    if (const auto question = blind_question(content_)) {
        const HWND asked = hwnd_;
        const std::wstring match = wide(question->match), leave = wide(question->leave),
                           cancel = L"Cancel";
        const TASKDIALOG_BUTTON buttons[] = {
            {IDYES, match.c_str()}, {IDNO, leave.c_str()}, {IDCANCEL, cancel.c_str()}};
        const int answer = this->question(question->title, question->text, buttons, IDYES, true);
        if (hwnd_ != asked || !hwnd_ || (answer != IDYES && answer != IDNO))
            return;
        edit.on = answer == IDYES;
    }
    send_comparison(edit);
}

// The comparison's own controls; false for another's command.
bool Editor::comparison_command(int id) {
    using Kind = ComparisonEdit::Kind;
    if (id == win::match_levels || id == win::match_timing) {
        const HWND box = id == win::match_levels ? c_.levels : c_.timing;
        send_comparison({.kind = id == win::match_levels ? Kind::match_levels : Kind::match_timing,
                         .on = SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED,
                         .filters = comparison_.filters});
        return true;
    }
    if ((id == win::compare_keep_first || id == win::compare_keep_first + 1) &&
        comparison_.versions) {
        send_comparison(
            comparison_.keeping(static_cast<std::size_t>(id - win::compare_keep_first)));
        return true;
    }
    if (id == win::compare_blind_start) {
        start_blind();
        return true;
    }
    if (id >= win::compare_blind_first &&
        id < win::compare_blind_first + static_cast<int>(c_.rounds.size())) {
        const auto& pressed =
            comparison_.rounds[static_cast<std::size_t>(id - win::compare_blind_first)];
        if (comparison_.blind && pressed.enabled)
            send_comparison({.kind = pressed.kind, .filters = comparison_.filters});
        return true;
    }
    if (id == win::compare_with) {
        compare_with_menu(); // May release this view: nothing after it.
        return true;
    }
    if (id < win::compare_play_first || id > win::compare_play_first + 1)
        return false;
    const auto& side = comparison_.sides[static_cast<std::size_t>(id - win::compare_play_first)];
    send_comparison({.kind = Kind::play, .letter = side.letter, .filters = comparison_.filters});
    return true;
}

// What the user does in Speakers; false for another control's command.
bool Editor::output_command(int id, int code, HWND control) {
    if (!control)
        return false;
    const Held held{*this};
    if (control == o_.name || control == o_.trim || control == o_.delay) {
        if (code == EN_CHANGE && !setting_text_)
            outputs_typed_ = control;
        else if (code == EN_KILLFOCUS && control == outputs_typed_) {
            apply_output_box(control);
            // Tab is an action of its own.
            refusal_kept_ = !refused_.empty() && GetKeyState(VK_TAB) >= 0;
        }
        return true;
    }
    if (control == o_.polarity || control == o_.delay_unit) {
        // A refresh under an open list can bring another filter, and another
        // output to adjust: what is chosen then is not for that one.
        if (code == CBN_DROPDOWN && control == o_.polarity)
            polarity_output_ = adjust_output_;
        if (code == CBN_CLOSEUP)
            polarity_output_.reset();
        const bool picked =
            code == CBN_SELENDOK ||
            (code == CBN_SELCHANGE && !SendMessageW(control, CB_GETDROPPEDSTATE, 0, 0));
        const bool second = SendMessageW(control, CB_GETCURSEL, 0, 0) == 1;
        const bool moved = control == o_.polarity && polarity_output_.has_value() &&
                           *polarity_output_ != adjust_output_;
        if (code == CBN_SELENDCANCEL || (picked && (!adjust_ || moved))) {
            outputs_unwritten_ = true;
            show_outputs();
        } else if (picked && control == o_.delay_unit) {
            chosen_delay_unit() = second ? DelayUnit::samples : DelayUnit::ms;
            outputs_unwritten_ = true;
            show_outputs();
        } else if (picked && second != adjust_->inverted) {
            OutputEdit edit;
            edit.kind = OutputEdit::Kind::polarity;
            edit.output = adjust_output_;
            edit.on = second;
            send_output(edit);
        }
        return true;
    }
    if (code != BN_CLICKED)
        return false;
    OutputEdit edit;
    switch (id) {
    case win::never_unfiltered:
        if (SendMessageW(o_.never, BM_GETCHECK, 0, 0) == BST_CHECKED) {
            edit.kind = OutputEdit::Kind::protect;
            edit.on = true;
            send_output(edit);
        } else {
            // Ticked until the answer.
            SendMessageW(o_.never, BM_SETCHECK, BST_CHECKED, 0);
            ask(unprotect_question()); // May release this view: nothing after it.
        }
        return true;
    case win::clear_solo:
        edit.kind = OutputEdit::Kind::clear_solo;
        send_output(edit);
        return true;
    case win::reset_all:
    case win::reset_one:
        if (const auto question = reset_question(
                content_, id == win::reset_one ? std::optional(adjust_output_) : std::nullopt))
            ask(*question); // May release this view: nothing after it.
        return true;
    default:
        return false;
    }
}

void Editor::show(const WindowContent& c) {
    const bool opened = opening_; // What a window opens with is not announced.
    opening_ = false;
    const bool versions = content_.comparison.versions;
    content_ = c;
    shown_ = c;
    // One layout for all the parts a new report changes.
    arrange_held_ = true;
    set_text(title_, wide(c.title));
    set_text(status_, wide(c.status_name));
    set_tip(status_, wide(c.status_help)); // PLUG-52: what the status word means.
    set_tip(bypass_, wide(c.bypass_help)); // DIAG-17: what bypass plays now.
    if (c.bypass_help != shown_bypass_help_) {
        screen_readers_.describe(bypass_, wide(c.bypass_help)); // DIAG-30: and read aloud.
        shown_bypass_help_ = c.bypass_help;
    }
    set_text(name_, wide(c.filter_name));
    set_tip(name_, wide(c.filter_name)); // PLUG-73: all of a long name, as on macOS.
    show_steps();
    comparison_note_.read(c, watching_);
    show_description();
    show_message(message_now(), !opened);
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
    // EDGE-26: Width likewise, which says why under it.
    if (stereo_width_ != SIZE_MAX) {
        Setting& s = settings_[stereo_width_];
        const bool applies = c.reverb.width_note.empty();
        set_text(width_note_, wide(applies ? words::dry_unchanged : c.reverb.width_note));
        for (HWND control : {s.control, s.value})
            EnableWindow(control, applies);
        if (applies)
            colours_.erase(s.label);
        else
            colours_[s.label] = grey_;
    }
    set_text(match_note_, crlf(wide(c.reverb.match)));
    set_text(match_advice_, wide(c.reverb.match_advice));
    set_text(delay_note_, wide(c.reverb.delay_note));
    set_text(reference_, details_text());
    show_list();
    rebuild_audio(c.audio);
    show_outputs();    // From the report,
    show_comparison(); // as the filters compared are.
    read_settings();   // The Latency row's note uses the rate.
    arrange_held_ = false;
    relayout();
    // Auto-Reload brings them while the user is elsewhere, so they are said.
    if (c.comparison.versions && !versions && !opened)
        screen_readers_.announce(description_, window_text(description_), true);
}

// PLUG-102: the problems area, from the report alone (top_message()), set
// only when the message changes, so a selection in its text and the fix's
// "Copied" confirmation stay while the window refreshes. The layout follows
// in show().
void Editor::show_message(const std::optional<TopMessage>& m, bool announce_it) {
    if (message_shown_ == m)
        return;
    const auto before = message_shown_;
    message_shown_ = m;
    ++message_count_; // PLUG-110, PLUG-117: the height is shared out again.
    if (!m) {
        if (copied_ == problem_fix_)
            copied_ = nullptr;
        clear_copied(problem_fix_copied_);
        return;
    }
    const std::wstring headline = crlf(wide(m->headline));
    set_text(headline_, headline);
    // Screen readers say which kind it is, as the symbol's shape and
    // colour do.
    const std::wstring said = wide(kind_word(m->kind)) + L": " + headline;
    screen_readers_.name(headline_, said);
    set_text(message_, message_text(*m));
    if (!before || before->action != m->action || before->button != m->button) {
        fix_action_ = m->action;
        set_text(problem_fix_, wide(m->button.empty() ? fix_title(m->action) : m->button));
        const bool steps = m->action == WindowAction::step_through;
        set_tip(problem_fix_, steps ? wide(step_through_help) : std::wstring());
        screen_readers_.describe(problem_fix_, steps ? wide(step_through_help) : std::wstring());
        if (copied_ == problem_fix_)
            copied_ = nullptr;
        clear_copied(problem_fix_copied_);
    }
    make_icon();
    make_tint();
    // A new problem while the window is open is said once, as it is shown;
    // a notice, or the same problem again, is not.
    if (message_announced(before, *m, !announce_it))
        screen_readers_.announce(headline_, said, true);
}

// The bar: shows `workspace`, remembered for the next window.
// PLUG-110: each workspace keeps its scroll position and the control it had
// focused; a control left focused in the workspace being hidden gives the
// focus to the bar, and a click on the bar gives it back to the control the
// workspace shown had focused (from the keyboard, it stays on the bar).
void Editor::select_workspace(Workspace workspace) {
    workspace_ = workspace;
    chosen_workspace() = workspace;
    show_workspaces(bar_clicked_);
}

bool Editor::speakers_control(HWND control) const {
    if (!control)
        return false;
    for (HWND own : {o_.summary,   o_.clear_peaks,    o_.input,    o_.never,      o_.clear_solo,
                     o_.reset_all, o_.list,           o_.heading,  o_.reset_one,  o_.name_label,
                     o_.name,      o_.polarity_label, o_.polarity, o_.trim_label, o_.trim,
                     o_.trim_unit, o_.delay_label,    o_.delay,    o_.delay_unit, o_.delay_other,
                     o_.line})
        if (own && (own == control || IsChild(own, control)))
            return true;
    return false;
}

// From the workspaces shown to those the bar, the box beside it (EDGE-2) and
// the window's width give now, laid out for them.
void Editor::show_workspaces(bool clicked) {
    const ShownWorkspaces was = std::exchange(showing_, shown());
    const ShownWorkspaces now = showing_;
    const auto place = [](const ShownWorkspaces& w) {
        return w.beside ? workspaces.size() : bar_index(w.workspace);
    };
    const std::size_t leaving = place(was), coming = place(now);
    const bool changed = leaving != coming;
    HWND back = nullptr; // The control that gets its focus back.
    if (was != now) {
        const HWND focused = GetFocus();
        const HWND focus = before_bar_ ? before_bar_ : focused;
        const auto inside = [&](HWND control) {
            return control && workspace_view_ && IsChild(workspace_view_, control);
        };
        const auto stays = [&](HWND control) {
            return now.shows(speakers_control(control) ? Workspace::speakers : was.workspace);
        };
        const HWND bar = workspace_buttons_[bar_index(now.workspace)];
        const HWND speakers = workspace_buttons_[bar_index(Workspace::speakers)];
        if (changed) {
            scrolled_[leaving] = workspace_scroll_;
            if (scrolled_[coming] >= 0)
                workspace_scroll_ = scrolled_[coming];
            else if (was.workspace != now.workspace)
                workspace_scroll_ = 0;
            focused_[leaving] = inside(focus) ? focus : nullptr;
            // From the bar with the mouse, or, as the window widens, from
            // the button Speakers had while it was narrow.
            if (clicked || (focused == speakers && !now.speakers_offered))
                back = focused_[coming];
        }
        if (inside(focused) && !stays(focused))
            SetFocus(was.beside && now.speakers_offered && speakers_control(focused) ? speakers
                                                                                     : bar);
        else if (focused && ((focused == speakers && !now.speakers_offered) ||
                             (focused == beside_ && !beside_fits())))
            SetFocus(bar);
        // EDGE-2: leaving Response stops an analysis it started.
        if (was.shows(Workspace::response) && !now.shows(Workspace::response) && controller)
            owner().stop_response();
        // EDGE-2: Speakers comes beside what Response shows.
        if (now.beside && !was.beside && was.workspace != Workspace::speakers)
            response_output_ = output_reached(response_source_, response_input_, response_output_);
        size_routing_columns();
        show_response();
        show_outputs();
        if (shown_) // A solo is said there in Speakers itself (EDGE-20).
            show_message(message_now(), false);
    }
    for (std::size_t i = 0; i < workspaces.size(); ++i)
        set_radio(workspace_buttons_[i], workspaces[i] == now.workspace);
    relayout();
    if (!was.shows(Workspace::speakers) && now.shows(Workspace::speakers))
        outputs_.reveal_selected();
    before_bar_ = nullptr;
    if (back && IsWindow(back) && IsWindowVisible(back) && IsChild(workspace_view_, back)) {
        restoring_ = true; // At the place kept, not scrolled to it.
        SetFocus(back);
        restoring_ = false;
    }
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
        making_ = workspace_sheet_;
        row.label = make(L"STATIC", L"", style | SS_ENDELLIPSIS, id);
        row.value = make(L"STATIC", L"", style, id + 1);
        row.note = make(L"STATIC", L"", style, id + 2);
        making_ = nullptr;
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

double Editor::plain(ParamID tag) {
    Parameter* p = parameter(tag);
    return p ? p->toPlain(controller->getParamNormalized(tag)) : NAN;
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

// PLUG-76: while Auto-Reload While Window Is Open is on, the file it watches
// ("Reloads when room.cfg changes.").
StepNote Editor::line_note() const {
    if (!comparison_note_.text().empty()) // EDGE-4: which needs the line.
        return {};
    const bool bypassed = controller && controller->getParamNormalized(bypass_id) >= 0.5;
    const auto aligned = bypass_note(content_, bypassed);
    if (!aligned.empty() || content_.comparison.newer) {
        const auto note = aligned.empty() ? newer_note(content_) : aligned;
        return {.text = note, .help = note};
    }
    if (auto stepped = step_note(content_); !stepped.text.empty())
        return stepped;
    return watched_note(watch_.path(), watch_.files(), watching_);
}

void Editor::show_line_note() {
    auto now = line_note();
    set_tip(watch_note_, crlf(wide(now.help)));
    if (now.text == noted_)
        return;
    noted_ = std::move(now.text);
    // relayout() writes it, cut to the width it has (PLUG-137).
    if (!arrange_held_)
        relayout();
}

// Shows the settings as the host has them now (automation, its own
// controls), except the one the user is dragging or typing.
void Editor::read_settings() {
    const double choice = gain_mode_ != SIZE_MAX ? plain(settings_[gain_mode_].tag) : NAN;
    const auto display = gain_display(choice, content_.reported_gain_mode);
    const bool automatic = display != GainDisplay::manual;
    const bool pending = display == GainDisplay::pending;
    if (gain_mode_ != SIZE_MAX && gain_mode_ > 0)
        manual_note_.read(content_.filter_request, content_.reported_gain_mode,
                          content_.manual_gain_db, choice, plain(settings_[gain_mode_ - 1].tag),
                          plain(match_loudness_id) >= 0.5);
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        Setting& s = settings_[i];
        const double value = i == gain_mode_ ? choice : plain(s.tag);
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
            // Show the Gain note only when the report matches the mode.
            if (i == gain_mode_)
                // EDGE-14: in Manual it says what Match loudness adds first.
                set_text(s.value, !manual_note_.text().empty() ? wide(manual_note_.text())
                                  : display == GainDisplay::automatic ||
                                          (display == GainDisplay::manual &&
                                           content_.reported_gain_mode == GainMode::set)
                                      ? wide(content_.gain_note)
                                      : L"");
            else
                set_text(s.value, wide(latency_choice_note(
                                      index, content_.sample_rate, content_.latency_waits,
                                      content_.latency_next_start, content_.reverb.delay_ms)));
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
    for (const auto& [box, tag] :
         {std::pair{match_, match_loudness_id}, {report_delay_, report_filter_delay_id}})
        if (box)
            SendMessageW(box, BM_SETCHECK, plain(tag) >= 0.5 ? BST_CHECKED : BST_UNCHECKED, 0);
    // PLUG-110: a note the host's change of mode or Latency showed or hid
    // stays in its slot: nothing moves, nothing is laid out.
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
    if (shown_)
        show_line_note();
}

// PLUG-119: Manual chosen in the menu takes over the gain that played, or
// is refused where Manual cannot go as low. False when there is no gain to
// take, and Manual is a choice like any other.
bool Editor::choose_manual() {
    refresh(); // The gain that plays now; the menu shows the old mode until the edit.
    const auto chosen = manual_note_.choose();
    if (chosen.gain_db) {
        edits_.close();
        owner().manual_from_window(*chosen.gain_db);
    }
    return chosen.refused || chosen.gain_db;
}

// One click on a box is one edit, so the host records it as one change.
void Editor::tick(ParamID tag, bool on) {
    controller->beginEdit(tag);
    owner().edit_from_window(tag, on ? 1.0 : 0.0);
    controller->endEdit(tag);
}

// EDGE-14: Match loudness takes Gain and its mode with it
// (ManualGainNote::match_loudness()).
void Editor::choose_match_loudness(bool on) {
    edits_.close();
    refresh(); // The gain that plays now; the box shows the old setting until the edit.
    if (const auto chosen = manual_note_.match_loudness(content_.reverb.match_gain, on);
        chosen.gain_db) {
        if (gain_mode_ != SIZE_MAX && gain_mode_ > 0)
            edits_.drop_typing(gain_mode_ - 1); // Older than this Gain.
        owner().manual_from_window(*chosen.gain_db, on);
    } else if (!chosen.refused) {
        tick(match_loudness_id, on);
    }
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
        if (const double now = plain(s.tag); std::isfinite(now) && at == position(s, now))
            return;
        edits_.drop_typing(i);
        edits_.set(i, value_at(s, at));
        const auto number = setting_text(plain(s.tag), s.minimum, s.maximum);
        setting_text_ = true;
        set_text(s.value, wide(number));
        setting_text_ = false;
        value_for_screen_readers(s, spoken_setting(number, utf8(s.unit)));
        return;
    }
}

void Editor::command(int id, int code, HWND control) {
    if (response_command(id, code, control))
        return; // EDGE-2 step 7: Response's controls.
    if (output_command(id, code, control))
        return; // EDGE-20: Speakers'. May have released this view.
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
            if (index >= 0 && plain(s.tag) == static_cast<double>(index))
                return; // The choice it already had.
            if (index >= 0 && !(i == gain_mode_ && index == 0 && choose_manual()))
                edits_.set(i, static_cast<double>(index));
            refresh(); // The report says when a new Latency takes effect; reads the settings.
            return;
        }
        if (!s.list && control == s.value) {
            // Leaving the box sets what was typed, wherever the focus goes;
            // VST3-47: Escape puts the setting back (control_key()), and
            // the window closing drops it (removed()), as on macOS.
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
    if (comparison_command(id)) // May release this view: nothing after it.
        return;
    switch (id) {
    case win::bypass:
        if (parameter(bypass_id))
            tick(bypass_id, SendMessageW(bypass_, BM_GETCHECK, 0, 0) == BST_CHECKED);
        refresh();
        break;
    case win::match_loudness:
        if (parameter(match_loudness_id))
            choose_match_loudness(SendMessageW(match_, BM_GETCHECK, 0, 0) == BST_CHECKED);
        refresh();
        break;
    case win::report_filter_delay:
        if (parameter(report_filter_delay_id))
            tick(report_filter_delay_id,
                 SendMessageW(report_delay_, BM_GETCHECK, 0, 0) == BST_CHECKED);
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
        else if (fix_action_ == WindowAction::step_through) {
            if (const std::string folder = content_.several_filters; !folder.empty())
                step(true, folder);
        } else if (const auto notice = outputs_notice(content_)) { // EDGE-20.
            if (notice->shows_outputs)
                select_workspace(Workspace::speakers);
            send_output(notice->edit);
        }
        break;
    case win::problem_example:
        examples_menu(); // May release this view: nothing after it.
        break;
    case win::problem_choose:
        choose_filter(); // May release this view: nothing after it.
        break;
    case win::previous_step:
    case win::next_step:
        step(id == win::next_step);
        break;
    case win::reference_toggle:
        reference_shown_ = SendMessageW(reference_toggle_, BM_GETCHECK, 0, 0) == BST_CHECKED;
        relayout();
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
        if (id == win::speakers_beside && control) {
            if (code == BN_CLICKED) {
                preferences_.beside = SendMessageW(beside_, BM_GETCHECK, 0, 0) == BST_CHECKED;
                if (const auto file = response_preferences_path(); !file.empty())
                    write_response_preferences(file, with_remembered_size(file, preferences_));
                show_workspaces();
            }
            break;
        }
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

bool Editor::load(const std::string& path, FileLoad how) {
    const Held held{*this}; // A host told of the new filter may close the window.
    const bool accepted = controller && !path.empty() && owner().load_file(path, how);
    // PLUG-45: not the examples, which Try an Example always lists.
    if (accepted && !is_try_example(path, examples_))
        remember_recent_file(path);
    shown_.reset();
    refresh(); // The report says what plays now, and why a refused file was refused.
    return accepted;
}

void Editor::step(bool next, const std::string& folder) {
    const Held held{*this}; // As load().
    const std::string last = last_step(content_);
    const bool stepped =
        controller && owner().load_file(folder, next ? FileLoad::next : FileLoad::previous);
    if (stepped)
        if (const auto now = owner().report(); now && !is_try_example(now->filter_path, examples_))
            remember_recent_step(now->filter_path, last);
    shown_.reset();
    refresh();
    if (!stepped) {
        MessageBeep(MB_OK); // The window says why, and the next press goes past it.
        return;
    }
    if (!hwnd_)
        return;
    screen_readers_.announce(name_, wide(content_.filter_name + ", " + step_note(content_).text),
                             true);
}

void Editor::take(const std::vector<std::string>& paths, FileLoad how) {
    const auto choice =
        choose_filter_files(paths, host_layout(content_), detail::libsndfile_files());
    if (!choice.refusal.empty()) {
        const auto message = files_refused(choice.refusal);
        confirm(message.title, message.text, {});
        return;
    }
    std::string path = choice.path;
    if (!choice.answers.empty()) {
        constexpr int first = 100; // Past the system's own buttons' numbers.
        std::vector<std::wstring> titles;
        titles.reserve(choice.answers.size());
        for (const auto& answer : choice.answers)
            titles.push_back(wide(answer.label));
        const std::wstring cancel = wide(words::cancel);
        std::vector<TASKDIALOG_BUTTON> buttons;
        for (std::size_t i = 0; i < titles.size(); ++i)
            buttons.push_back({first + static_cast<int>(i), titles[i].c_str()});
        buttons.push_back({IDCANCEL, cancel.c_str()});
        // Windows has a default button always: Cancel, where no answer is
        // more likely than another.
        const int chosen =
            question(choice.title, choice.text, buttons, choice.preset ? first : IDCANCEL, true);
        if (chosen < first || static_cast<std::size_t>(chosen - first) >= titles.size())
            return;
        path = choice.answers[static_cast<std::size_t>(chosen - first)].path;
    }
    if (!load(path, how))
        MessageBeep(MB_OK); // The window says why.
}

// The system's file dialog, owned by the host's window. Show runs a modal
// loop in which the host may remove and release this view: the caller holds a
// reference meanwhile, removing it closes the dialog, and a file chosen for
// a window that has gone is not used.
std::vector<std::string>
Editor::ask_file(const std::string& title,
                 const std::function<win::FileDialog::Chosen(const std::wstring&)>& show) {
    if (!hwnd_)
        return {};
    stop_choosing();
    const auto request = choose_requests_.start();
    win::FileDialog::Chosen chosen;
    {
        struct ModalGuard {
            int& count;
            explicit ModalGuard(int& c) : count(c) {
                ++count;
            }
            ~ModalGuard() {
                --count;
            }
        } modal{modal_};
        chosen = show(wide(title));
    }
    if (!chosen.opened) {
        log("Cannot open " + title + ". Windows error " + hresult_text(chosen.result));
        MessageBeep(MB_OK);
        return {};
    }
    // Forgotten: the window closed, or a newer request replaced it.
    if (!choose_requests_.finish(request) || !hwnd_ ||
        chosen.result == HRESULT_FROM_WIN32(ERROR_CANCELLED))
        return {};
    if (chosen.paths.empty()) {
        log(title + " returned no file. Windows result " + hresult_text(chosen.result));
        MessageBeep(MB_OK);
        return {};
    }
    std::vector<std::string> paths;
    for (const auto& path : chosen.paths)
        paths.push_back(utf8(path));
    return paths;
}

void Editor::choose_filter(bool beside) {
    const Held held{*this};
    const auto paths =
        ask_file(beside ? compare_title : words::choose_filter, [&](const auto& title) {
            return dialog_.show(hwnd_, title, wide(choose_button));
        });
    if (!paths.empty())
        take(paths, beside ? FileLoad::beside : FileLoad::chosen);
}

void Editor::choose_folder() {
    const Held held{*this};
    const auto paths = ask_file(words::choose_folder_title, [&](const auto& title) {
        return dialog_.folder(hwnd_, title, wide(choose_button));
    });
    if (!paths.empty())
        take(paths, FileLoad::chosen);
}

// Whether it can be done comes before the file dialog, and whether to use the
// copy after it: it is then a filter chosen like any other, which the plug-in
// recognises.
void Editor::save_aligned_copy() {
    const Held held{*this};
    if (!controller || !hwnd_ || !aligned_copy_item(content_).enabled)
        return;
    const auto refused = [&](const Advice& why) {
        if (why.empty())
            return false;
        const auto message = aligned_copy_refused(why);
        confirm(message.title, message.text, message.button);
        return true;
    };
    if (refused(owner().save_aligned_copy({})))
        return;
    const auto offered = detail::utf8_path(aligned_copy_path(content_.filter_path));
    const auto chosen = ask_file(words::save_aligned_title, [&](const auto& title) {
        return dialog_.save(hwnd_, title, wide(words::save_button), offered);
    });
    if (chosen.empty())
        return;
    const auto path = named_cfg(chosen.front());
    if (refused(owner().save_aligned_copy(path)) || !hwnd_)
        return;
    refresh();
    const auto message = aligned_copy_saved(content_, path);
    if (confirm(message.title, message.text, message.button, words::not_now) && !load(path))
        MessageBeep(MB_OK);
}

void Editor::stop_choosing() {
    choose_requests_.stop();
    dialog_.close();
}

// PLUG-50: the Choose Filter menu, under its button: Choose File…, Choose
// Folder of Rates…, Previous and Next Filter File (EDGE-19), Try an
// Example (PLUG-45), Reload (named for the file, as "Reload room.cfg"),
// Auto-Reload While Window Is Open, then the recent files ("room.cfg —
// Filters") and Clear Recent Filters.
void Editor::filter_menu() {
    MenuGuard menu{CreatePopupMenu()};
    if (!menu.handle)
        return;
    const std::string path = watch_.path();
    const UINT reloadable = path.empty() ? MF_GRAYED : 0;
    const std::wstring reload = wide(reload_title(path));
    AppendMenuW(menu.handle, MF_STRING, win::menu_choose,
                wide(choose_file_title(content_)).c_str());
    AppendMenuW(menu.handle, MF_STRING, win::menu_folder, wide(words::choose_folder).c_str());
    const auto steps = step_controls(content_);
    for (const auto& [id, title] : {std::pair{win::menu_previous, words::previous_filter},
                                    {win::menu_next, words::next_filter}})
        AppendMenuW(menu.handle, MF_STRING | (steps.enabled ? 0u : MF_GRAYED), id,
                    wide(steps.enabled ? title : title + (" \u2014 " + steps.reason)).c_str());
    // PLUG-45: Try an Example, a submenu of the examples in this bundle;
    // greyed, naming the folder checked, without them (PLUG-119).
    const auto examples = try_entries(examples_);
    if (examples.empty()) {
        AppendMenuW(
            menu.handle, MF_STRING | MF_GRAYED, 0,
            wide(std::string(words::try_an_example) + " \u2014 " + no_examples(examples_)).c_str());
    } else if (MenuGuard tries{example_menu(examples)}; tries.handle) {
        if (AppendMenuW(menu.handle, MF_POPUP, reinterpret_cast<UINT_PTR>(tries.handle),
                        wide(words::try_an_example).c_str()))
            tries.release();
    }
    AppendMenuW(menu.handle, MF_STRING | reloadable, win::menu_reload, reload.c_str());
    AppendMenuW(menu.handle, MF_STRING | reloadable | (watching_ ? MF_CHECKED : 0), win::menu_watch,
                wide(words::auto_reload).c_str());
    // EDGE-20. A greyed one says why, as the comparison's below do.
    const auto copy = aligned_copy_item(content_);
    AppendMenuW(menu.handle, MF_STRING | (copy.enabled ? 0u : MF_GRAYED), win::menu_save_aligned,
                wide(copy.enabled ? words::save_aligned_copy
                                  : words::save_aligned_copy + (" \u2014 " + copy.help))
                    .c_str());
    // EDGE-4: what can be compared with the filter, and done to the two; one
    // that cannot says why, as a menu shows no tooltips.
    const auto compared = comparison_items(content_);
    for (std::size_t i = 0; i < compared.size(); ++i) {
        const auto& item = compared[i];
        if (i == 0 || item.separated)
            AppendMenuW(menu.handle, MF_SEPARATOR, 0, nullptr);
        const auto title =
            menu_words(item.enabled ? item.title : item.title + " \u2014 " + item.help);
        AppendMenuW(menu.handle,
                    MF_STRING | (item.enabled ? 0u : MF_GRAYED) | (item.checked ? MF_CHECKED : 0u),
                    win::menu_compare_first + i, title.c_str());
    }
    AppendMenuW(menu.handle, MF_SEPARATOR, 0, nullptr);
    const auto entries = recent_entries(recent_files());
    if (entries.empty()) {
        AppendMenuW(menu.handle, MF_STRING | MF_GRAYED, 0, wide(words::no_recent_filters).c_str());
    } else {
        AppendMenuW(menu.handle, MF_STRING | MF_GRAYED, 0,
                    wide(words::recent_filters).c_str()); // A heading.
        for (std::size_t i = 0; i < entries.size(); ++i)
            AppendMenuW(menu.handle, MF_STRING, win::menu_recent_first + i,
                        wide(entries[i].title).c_str());
        AppendMenuW(menu.handle, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu.handle, MF_STRING, win::menu_clear_recent,
                    wide(words::clear_recent_filters).c_str());
    }
    RECT button;
    GetWindowRect(choose_, &button);
    struct RefGuard {
        Editor& editor;
        explicit RefGuard(Editor& e) : editor(e) {
            editor.addRef();
        }
        ~RefGuard() {
            editor.release();
        }
    } keep{*this}; // The menu runs a modal loop, as the file dialog does.
    int chosen = 0;
    {
        struct ModalGuard {
            Editor& editor;
            explicit ModalGuard(Editor& e) : editor(e) {
                ++editor.modal_;
            }
            ~ModalGuard() {
                editor.screen_readers_.menu_closed();
                --editor.modal_;
            }
        } modal{*this};
        chosen = TrackPopupMenu(menu.handle, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN,
                                button.left, button.bottom, 0, hwnd_, nullptr);
    }
    DestroyMenu(menu.release());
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
    } else if (hwnd_ && chosen >= win::menu_compare_first &&
               static_cast<std::size_t>(chosen - win::menu_compare_first) < compared.size()) {
        choose_comparison(compared[static_cast<std::size_t>(chosen - win::menu_compare_first)]);
    } else if (hwnd_ && chosen) {
        menu_command(chosen);
    }
}

HMENU Editor::example_menu(const std::vector<RecentEntry>& examples) const {
    MenuGuard menu{CreatePopupMenu()};
    if (!menu.handle)
        return nullptr;
    for (std::size_t i = 0; i < examples.size(); ++i)
        AppendMenuW(menu.handle, MF_STRING, win::menu_example_first + i,
                    wide(examples[i].title).c_str());
    if (examples.empty())
        AppendMenuW(menu.handle, MF_STRING | MF_GRAYED, 0, wide(no_examples(examples_)).c_str());
    return menu.release();
}

// PLUG-119: with nothing loaded, the box's Try an Example: the same
// examples as the Choose Filter menu's, or the folder checked for them.
void Editor::examples_menu() {
    const auto examples = try_entries(examples_);
    HMENU menu = example_menu(examples);
    if (!menu)
        return;
    struct RefGuard {
        Editor& editor;
        explicit RefGuard(Editor& e) : editor(e) {
            editor.addRef();
        }
        ~RefGuard() {
            editor.release();
        }
    } keep{*this}; // The menu runs a modal loop, as Choose Filter's does.
    const int chosen = drop_menu(menu, problem_example_);
    if (hwnd_ && chosen >= win::menu_example_first &&
        static_cast<std::size_t>(chosen - win::menu_example_first) < examples.size() &&
        !load(examples[static_cast<std::size_t>(chosen - win::menu_example_first)].path))
        MessageBeep(MB_OK);
}

// Drops `menu` under `button` and destroys it; returns the command chosen,
// or 0. Callers must hold a COM reference across the modal loop.
int Editor::drop_menu(HMENU menu, HWND button) {
    MenuGuard guard{menu};
    RECT area;
    GetWindowRect(button, &area);
    struct ModalGuard {
        Editor& editor;
        HWND button;
        ModalGuard(Editor& e, HWND b) : editor(e), button(b) {
            ++editor.modal_;
            editor.screen_readers_.menu_open(button, true);
        }
        ~ModalGuard() {
            editor.screen_readers_.menu_open(button, false);
            editor.screen_readers_.menu_closed();
            --editor.modal_;
        }
    } modal{*this, button};
    return TrackPopupMenu(guard.handle, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN, area.left,
                          area.bottom, 0, hwnd_, nullptr);
}

// A Choose Filter menu command, sent as WM_COMMAND or chosen in the menu (a
// recent file chosen there loads the entry the menu showed, above).
void Editor::menu_command(int id) {
    switch (id) {
    case win::menu_choose:
        choose_filter(); // May release this view: nothing after it.
        return;
    case win::menu_folder:
        choose_folder(); // May release this view: nothing after it.
        return;
    case win::menu_previous:
    case win::menu_next:
        if (step_controls(content_).enabled)
            step(id == win::menu_next);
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
    case win::menu_save_aligned:
        save_aligned_copy(); // May release this view: nothing after it.
        return;
    case win::menu_clear_recent:
        if (!forget_recent_files())
            MessageBeep(MB_OK);
        return;
    default:
        break;
    }
    if (id >= win::menu_with_first) { // EDGE-4.
        const auto& choices = comparison_.compare_with.choices;
        const auto i = static_cast<std::size_t>(id - win::menu_with_first);
        if (i < choices.size()) {
            const auto edit = choices[i].edit;
            send_comparison(edit); // May release this view: nothing after it.
        }
        return;
    }
    if (id >= win::menu_compare_first) {
        const auto items = comparison_items(content_);
        const auto i = static_cast<std::size_t>(id - win::menu_compare_first);
        if (i < items.size())
            choose_comparison(items[i]); // May release this view: nothing after it.
        return;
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
    if (path.empty() || !load(path, FileLoad::reload))
        MessageBeep(MB_OK);
}

// Auto-Reload While Window Is Open checks once a second, even when the
// program changing the file is in front.
void Editor::check_files() {
    if (!hwnd_ || !IsWindowVisible(hwnd_) || !watching_)
        return;
    // The host may have replaced the filter (a preset, an undo) while the
    // window was not reading the report: reload_due() reads it again and
    // gives only the file that still plays.
    if (const auto path = watch_.reload_due([this] { refresh(); }))
        load(*path, FileLoad::follow);
}

// PLUG-118: Copy Diagnostics, from its own button or the problem's fix
// (`pressed`). Both buttons keep their titles and accessible names; the
// confirmation shows beside whichever was pressed and screen readers announce
// it.
void Editor::copy_diagnostics(HWND pressed) {
    const std::string text = controller ? owner().diagnostics() : std::string();
    const bool success = win::copy_text(hwnd_, crlf(wide(text)));
    if (!success)
        MessageBeep(MB_OK);
    HWND status = pressed == problem_fix_ ? problem_fix_copied_ : diagnostics_copied_;
    HWND other = pressed == problem_fix_ ? diagnostics_copied_ : problem_fix_copied_;
    clear_copied(other);
    copied_ = pressed;
    show_copied(status, pressed, success);
    screen_readers_.announce(
        pressed, wide(success ? words::diagnostics_copied : words::diagnostics_not_copied),
        !success);
    SetTimer(hwnd_, win::copied_timer, static_cast<UINT>(copied_ms), nullptr);
}

void Editor::show_copied(HWND label, HWND button, bool success) {
    if (!label)
        return;
    colours_[label] = success ? grey_ : failure_colour;
    set_text(label, wide(success ? words::copied : words::copy_failed));
    RECT area{};
    GetClientRect(label, &area);
    if (button && IsWindowVisible(button) && area.right > area.left)
        ShowWindow(label, SW_SHOWNA);
    InvalidateRect(label, nullptr, TRUE);
}

void Editor::clear_copied(HWND label) {
    if (!label)
        return;
    set_text(label, L"");
    ShowWindow(label, SW_HIDE);
}

// Selects the log in File Explorer, or opens its folder when the file is not
// there yet.
void Editor::show_log() {
    const std::string log = content_.log_path;
    if (log.empty()) {
        MessageBeep(MB_OK);
        return;
    }
    if (!win::show_in_explorer(hwnd_, detail::utf8_path(log)))
        MessageBeep(MB_OK);
}

// The files dropped on the window, as if chosen. Not under a dialog or a
// menu of its own, which may be asking about others.
void Editor::dropped(HDROP drop) {
    std::vector<std::string> paths;
    for (const auto& path : win::dropped_files(drop))
        paths.push_back(utf8(path));
    if (paths.empty())
        return;
    if (modal_) {
        MessageBeep(MB_OK);
        return;
    }
    const Held held{*this};
    take(paths, FileLoad::chosen);
}
} // namespace

#ifdef CONVOLVER_TEST_DPI
namespace win {
void set_test_monitor(TestMonitor monitor) noexcept {
    test_monitor_ = monitor;
}
} // namespace win
#endif

IPlugView* create_editor(Controller& controller) {
    return new Editor(controller);
}
bool has_editor() noexcept {
    return true;
}
} // namespace convolver::vst3
