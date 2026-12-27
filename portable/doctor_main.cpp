// SPDX-License-Identifier: GPL-2.0-or-later
// DIAG-51: Convolver Doctor, a small Windows program that describes Convolver
// on this computer (doctor.hpp) for a user to send with a problem report. It
// loads no Convolver code and changes nothing; the only file it writes is the
// one the user chooses with Save As or --save.
//
//   convolver-doctor                 the window: the report, Refresh, Copy
//                                    Report, Save As and Close
//   convolver-doctor --save FILE     write the report to FILE (UTF-8)
//   convolver-doctor --text          write the report to standard output
//
// Exit status from --save and --text: 0 when nothing needs attention, 1 when
// something does, 2 when the report could not be made or written or the
// command line is wrong. It is a window program, so cmd.exe waits for it
// and sets ERRORLEVEL only with "start /wait"; PowerShell waits when its
// output is redirected.
#include "convolver_version.hpp"
#include "doctor_windows.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// After windows.h, which it needs.
#include <commdlg.h>

#include <algorithm>
#include <exception>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace convolver::doctor;

// The report, or, if something on this computer stopped it, a report that
// says what (status 2 from the command line).
struct Outcome {
    Report report;
    bool finished = true;
};
Outcome current_report() {
    try {
        const auto registry = windows_registry();
        const auto computer = this_computer(*registry);
        return {make_report(computer, this_account_places(computer), *registry,
                            CONVOLVER_VERSION_STRING, local_now())};
    } catch (const std::exception& e) {
        return {{std::string("Convolver Doctor ") + CONVOLVER_VERSION_STRING +
                     " could not finish its report: " + e.what() +
                     "\nPlease send this message with your problem report.\n",
                 1},
                false};
    } catch (...) {
        return {{std::string("Convolver Doctor ") + CONVOLVER_VERSION_STRING +
                     " could not finish its report, for a reason it cannot name.\nPlease send "
                     "this message with your problem report.\n",
                 1},
                false};
    }
}

// UTF-8 with its byte order mark, so that every Notepad reads it as UTF-8.
std::string saved_text(const std::string& text) {
    return "\xEF\xBB\xBF" + text;
}

// The report with Windows line ends, as Notepad, mail programs and edit
// controls expect.
std::string windows_lines(const std::string& text) {
    std::string out;
    out.reserve(text.size() + text.size() / 16);
    for (const char c : text) {
        if (c == '\n')
            out += '\r';
        out += c;
    }
    return out;
}

std::wstring error_text(DWORD error) {
    wchar_t* message = nullptr;
    const DWORD size = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, error, 0, reinterpret_cast<wchar_t*>(&message), 0, nullptr);
    std::wstring text = size && message ? std::wstring(message, size) : L"";
    LocalFree(message);
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r' || text.back() == L' '))
        text.pop_back();
    return text.empty() ? L"Windows error " + std::to_wstring(error) : text;
}

// Writes every byte to `handle`; returns false on a write error or short write.
bool write_all(HANDLE handle, std::string_view bytes) {
    std::size_t sent = 0;
    while (sent < bytes.size()) {
        const auto chunk = static_cast<DWORD>(
            std::min<std::size_t>(bytes.size() - sent, std::numeric_limits<DWORD>::max()));
        DWORD written = 0;
        if (!WriteFile(handle, bytes.data() + sent, chunk, &written, nullptr) || written == 0)
            return false;
        sent += written;
    }
    return true;
}

// Writes the file whole; on failure, Windows' reason.
bool write_file(const std::wstring& path, const std::string& bytes, std::wstring& why) {
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        why = error_text(GetLastError());
        return false;
    }
    const bool ok = write_all(file, bytes);
    if (!ok)
        why = error_text(GetLastError());
    if (!CloseHandle(file) && ok) {
        why = error_text(GetLastError());
        return false;
    }
    return ok;
}

// --- Command line ---------------------------------------------------------

void write_error(const std::wstring& message) {
    const auto text = narrow(message) + "\r\n";
    HANDLE error = GetStdHandle(STD_ERROR_HANDLE);
    if (error && error != INVALID_HANDLE_VALUE && write_all(error, text))
        return;
    MessageBoxW(nullptr, message.c_str(), L"Convolver Doctor", MB_ICONERROR | MB_OK);
}

int command_line(const std::vector<std::wstring>& arguments) {
    const auto usage = [] {
        write_error(L"Usage: convolver-doctor [--save FILE | --text]\r\n"
                    L"With no option, Convolver Doctor opens its window.");
        return 2;
    };
    if (arguments[0] == L"--save") {
        if (arguments.size() != 2)
            return usage();
        const auto outcome = current_report();
        std::wstring why;
        if (!write_file(arguments[1], saved_text(windows_lines(outcome.report.text)), why)) {
            write_error(L"Convolver Doctor could not write " + arguments[1] + L": " + why);
            return 2;
        }
        return !outcome.finished ? 2 : outcome.report.problems ? 1 : 0;
    }
    if (arguments[0] == L"--text") {
        if (arguments.size() != 1)
            return usage();
        // A window program has no console of its own: use its parent's, if
        // standard output is not already redirected.
        HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
        if (!out || out == INVALID_HANDLE_VALUE) {
            AttachConsole(ATTACH_PARENT_PROCESS);
            out = GetStdHandle(STD_OUTPUT_HANDLE);
        }
        const auto outcome = current_report();
        const auto text = windows_lines(outcome.report.text);
        if (!out || out == INVALID_HANDLE_VALUE || !write_all(out, text)) {
            write_error(L"Convolver Doctor could not write to standard output. Use --save FILE.");
            return 2;
        }
        return !outcome.finished ? 2 : outcome.report.problems ? 1 : 0;
    }
    return usage();
}

// --- The window -------------------------------------------------------------

enum Control : int {
    intro_id = 100,
    report_id,
    refresh_id,
    copy_id,
    save_id,
};

struct Window {
    HWND self = nullptr, intro = nullptr, report = nullptr;
    std::vector<HWND> buttons;
    HFONT text_font = nullptr, report_font = nullptr;
    UINT dpi = 96;
    std::string text; // The report shown, with Windows line ends.
};
Window window;

UINT dpi_of(HWND hwnd) {
    using GetDpiForWindowFunction = UINT(WINAPI*)(HWND);
    if (const HMODULE user = GetModuleHandleW(L"user32.dll"))
        if (const auto function = reinterpret_cast<GetDpiForWindowFunction>(
                reinterpret_cast<void*>(GetProcAddress(user, "GetDpiForWindow"))))
            if (const UINT dpi = function(hwnd))
                return dpi;
    const HDC screen = GetDC(nullptr);
    const int dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(nullptr, screen);
    return dpi > 0 ? static_cast<UINT>(dpi) : 96;
}

int scaled(int pixels) {
    return MulDiv(pixels, static_cast<int>(window.dpi), 96);
}

// Windows' message font at this window's DPI, and a fixed-width font of the
// same height for the report, whose columns line up.
void make_fonts() {
    if (window.text_font)
        DeleteObject(window.text_font);
    if (window.report_font)
        DeleteObject(window.report_font);
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    using ForDpiFunction = BOOL(WINAPI*)(UINT, UINT, void*, UINT, UINT);
    const HMODULE user = GetModuleHandleW(L"user32.dll");
    const auto for_dpi = user ? reinterpret_cast<ForDpiFunction>(reinterpret_cast<void*>(
                                    GetProcAddress(user, "SystemParametersInfoForDpi")))
                              : nullptr;
    if (!(for_dpi && for_dpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, window.dpi))) {
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0);
        metrics.lfMessageFont.lfHeight =
            MulDiv(metrics.lfMessageFont.lfHeight, static_cast<int>(window.dpi), 96);
    }
    window.text_font = CreateFontIndirectW(&metrics.lfMessageFont);
    LOGFONTW fixed = metrics.lfMessageFont;
    wcscpy_s(fixed.lfFaceName, L"Consolas");
    fixed.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
    window.report_font = CreateFontIndirectW(&fixed);
    for (HWND control : window.buttons)
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(window.text_font), TRUE);
    SendMessageW(window.intro, WM_SETFONT, reinterpret_cast<WPARAM>(window.text_font), TRUE);
    SendMessageW(window.report, WM_SETFONT, reinterpret_cast<WPARAM>(window.report_font), TRUE);
}

void layout() {
    RECT client{};
    GetClientRect(window.self, &client);
    const int margin = scaled(12), gap = scaled(8), button_height = scaled(28),
              button_width = scaled(116), intro_height = scaled(40);
    const int width = client.right - client.left, height = client.bottom - client.top;
    MoveWindow(window.intro, margin, margin, std::max(0, width - 2 * margin), intro_height, TRUE);
    const int buttons_top = height - margin - button_height;
    const int report_top = margin + intro_height + gap;
    MoveWindow(window.report, margin, report_top, std::max(0, width - 2 * margin),
               std::max(0, buttons_top - gap - report_top), TRUE);
    // Refresh at the left; Copy Report, Save As and Close at the right.
    MoveWindow(window.buttons[0], margin, buttons_top, button_width, button_height, TRUE);
    int x = width - margin - button_width;
    for (std::size_t i = window.buttons.size(); i-- > 1;) {
        MoveWindow(window.buttons[i], x, buttons_top, button_width, button_height, TRUE);
        x -= button_width + gap;
    }
}

void show_report() {
    const auto outcome = current_report();
    const auto& report = outcome.report;
    window.text = windows_lines(report.text);
    SendMessageW(window.report, EM_SETLIMITTEXT, 0, 0);
    SetWindowTextW(window.report, wide(window.text).c_str());
    const std::wstring intro =
        !outcome.finished ? L"Convolver Doctor could not finish its report. It changed nothing "
                            L"on this computer. Please send the message below with your "
                            L"problem report."
        : report.problems == 0
            ? L"Convolver Doctor found nothing that needs attention. It changed nothing on this "
              L"computer. To report a problem, copy this report into your message or save it."
            : L"Convolver Doctor found " + std::to_wstring(report.problems) +
                  (report.problems == 1 ? L" thing that needs" : L" things that need") +
                  L" attention, listed first. It changed nothing on this computer. To report a "
                  L"problem, copy this report into your message or save it.";
    SetWindowTextW(window.intro, intro.c_str());
}

void copy_report() {
    const auto text = wide(window.text);
    if (!OpenClipboard(window.self))
        return;
    EmptyClipboard();
    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* target = GlobalLock(memory)) {
            std::copy_n(text.c_str(), text.size() + 1, static_cast<wchar_t*>(target));
            GlobalUnlock(memory);
            if (SetClipboardData(CF_UNICODETEXT, memory))
                SetWindowTextW(window.intro, L"The report is on the clipboard: paste it into your "
                                             L"message. Convolver Doctor changed nothing on this "
                                             L"computer.");
            else
                GlobalFree(memory);
        } else
            GlobalFree(memory);
    }
    CloseClipboard();
}

void save_report() {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    std::wstring name = L"Convolver Doctor report " + std::to_wstring(now.wYear) + L"-" +
                        (now.wMonth < 10 ? L"0" : L"") + std::to_wstring(now.wMonth) + L"-" +
                        (now.wDay < 10 ? L"0" : L"") + std::to_wstring(now.wDay) + L".txt";
    name.resize(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner = window.self;
    dialog.lpstrFilter = L"Text files (*.txt)\0*.txt\0All files\0*.*\0";
    dialog.lpstrFile = name.data();
    dialog.nMaxFile = static_cast<DWORD>(name.size());
    dialog.lpstrDefExt = L"txt";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetSaveFileNameW(&dialog))
        return;
    const std::wstring path(name.c_str());
    std::wstring why;
    if (!write_file(path, saved_text(window.text), why))
        MessageBoxW(window.self,
                    (L"The report could not be saved as " + path + L".\r\n\r\n" + why).c_str(),
                    L"Convolver Doctor", MB_ICONERROR | MB_OK);
}

LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_CREATE: {
        window.self = hwnd;
        window.dpi = dpi_of(hwnd);
        const auto instance = reinterpret_cast<CREATESTRUCTW*>(l)->hInstance;
        const auto child = [&](const wchar_t* type, const wchar_t* text, DWORD style, int id,
                               DWORD extended = 0) {
            return CreateWindowExW(extended, type, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
                                   hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   instance, nullptr);
        };
        // The text before the report names it for screen readers.
        window.intro = child(L"STATIC", L"Report:", SS_LEFT, intro_id);
        window.report =
            child(L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_NOHIDESEL,
                  report_id, WS_EX_CLIENTEDGE);
        window.buttons = {
            child(L"BUTTON", L"&Refresh", WS_TABSTOP | BS_PUSHBUTTON, refresh_id),
            child(L"BUTTON", L"&Copy Report", WS_TABSTOP | BS_DEFPUSHBUTTON, copy_id),
            child(L"BUTTON", L"&Save As\u2026", WS_TABSTOP | BS_PUSHBUTTON, save_id),
            child(L"BUTTON", L"Close", WS_TABSTOP | BS_PUSHBUTTON, IDCANCEL),
        };
        make_fonts();
        show_report();
        layout();
        SetFocus(window.buttons[1]);
        return 0;
    }
    case WM_SIZE:
        layout();
        return 0;
    case WM_GETMINMAXINFO: {
        auto* limits = reinterpret_cast<MINMAXINFO*>(l);
        limits->ptMinTrackSize = {scaled(560), scaled(360)};
        return 0;
    }
    case 0x02E0: { // WM_DPICHANGED
        window.dpi = HIWORD(w);
        const auto* suggested = reinterpret_cast<const RECT*>(l);
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        make_fonts();
        layout();
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case refresh_id:
            show_report();
            return 0;
        case IDOK: // Enter: the default button.
        case copy_id:
            copy_report();
            return 0;
        case save_id:
            save_report();
            return 0;
        case IDCANCEL: // Escape, or Close.
            DestroyWindow(hwnd);
            return 0;
        default:
            break;
        }
        break;
    case WM_CTLCOLORSTATIC:
        // The read-only report keeps an ordinary text background.
        if (reinterpret_cast<HWND>(l) == window.report) {
            SetBkColor(reinterpret_cast<HDC>(w), GetSysColor(COLOR_WINDOW));
            SetTextColor(reinterpret_cast<HDC>(w), GetSysColor(COLOR_WINDOWTEXT));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, message, w, l);
}

int open_window(HINSTANCE instance) {
    WNDCLASSEXW type{};
    type.cbSize = sizeof type;
    type.lpfnWndProc = procedure;
    type.hInstance = instance;
    type.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    type.lpszClassName = L"ConvolverDoctor";
    if (!RegisterClassExW(&type))
        return 2;
    const UINT dpi = dpi_of(nullptr);
    const HWND hwnd = CreateWindowExW(
        WS_EX_CONTROLPARENT, type.lpszClassName,
        (L"Convolver Doctor " + wide(CONVOLVER_VERSION_STRING)).c_str(), WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(820, static_cast<int>(dpi), 96),
        MulDiv(640, static_cast<int>(dpi), 96), nullptr, nullptr, instance, nullptr);
    if (!hwnd)
        return 2;
    ShowWindow(hwnd, SW_SHOWNORMAL);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        // Tab, Shift+Tab, Enter and Escape move and press as in a dialog.
        if (IsDialogMessageW(hwnd, &message))
            continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (window.text_font)
        DeleteObject(window.text_font);
    if (window.report_font)
        DeleteObject(window.report_font);
    return 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int count = 0;
    wchar_t** list = CommandLineToArgvW(GetCommandLineW(), &count);
    std::vector<std::wstring> arguments;
    for (int i = 1; list && i < count; ++i)
        arguments.emplace_back(list[i]);
    LocalFree(list);
    if (!arguments.empty())
        return command_line(arguments);
    return open_window(instance);
}
