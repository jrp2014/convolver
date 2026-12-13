// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-101, step 0 of the filter banks plan
// (docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-and-sizes):
// jrp's Option E window laid out with Windows' standard controls, at the
// sizes Convolver's Windows window gives them (its editor_win.cpp:
// buttons 23 units of 1/96 inch, boxes 21, check boxes 17, the system's
// message font), for each mock-up in option_e_content.hpp. As the macOS
// probe (option_e_probe.mm), it reports the height each window needs with
// the plot at its least against the target size, each row's natural width
// against the width it has, the controls without an accessible name and the
// contrast of the system colours it draws with, and keeps a picture of each
// window (a .bmp). The Windows window has no dark theme (Win32's standard
// controls have no supported one), so it draws in the system's colours only.
// A design tool, not a test of the plug-in.
//
//   option_e_probe_win.exe option-e
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "option_e_content.hpp"
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <commctrl.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#if defined(_MSC_VER)
#pragma comment(lib, "comctl32.lib")
#pragma comment(                                                                                   \
    linker,                                                                                        \
    "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

namespace e = option_e;
namespace fs = std::filesystem;

namespace {

constexpr int button_height = 23, box_height = 21, check_height = 17;

std::wstring wide(const char* utf8) {
    if (!utf8 || !*utf8)
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out.data(), n);
    out.resize(static_cast<std::size_t>(n - 1));
    return out;
}

HFONT body = nullptr, small_font = nullptr, strong = nullptr;
HDC measure = nullptr;
std::set<HWND> grey; // Secondary text.
HWND plot = nullptr; // The owner-drawn plot.
bool plot_decay = false, plot_compared = false;
int plot_selected = 0;

SIZE extent(HFONT font, const std::wstring& text) {
    SelectObject(measure, font);
    SIZE s{};
    GetTextExtentPoint32W(measure, text.c_str(), static_cast<int>(text.size()), &s);
    return s;
}
int wrapped_height(HFONT font, const std::wstring& text, int wide_px) {
    SelectObject(measure, font);
    RECT r{0, 0, wide_px, 0};
    DrawTextW(measure, text.c_str(), static_cast<int>(text.size()), &r,
              DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    return r.bottom;
}

struct Item {
    HWND hwnd = nullptr;
    int w = 0, h = 0;
    bool right = false; // This and what follows are pushed to the row's end.
};
struct Row {
    std::string name;
    std::string section;
    std::vector<Item> items;
    int spacing = 6;
    int before = 0; // Space above the row.
    int indent = 0; // Inside a box.
    bool plot = false;
    bool width_matters = true;
    int available = 0;
};

class Probe {
  public:
    Probe(HWND parent, int column_left, int column_wide)
        : parent_(parent), left_(column_left), wide_(column_wide) {}

    HWND make(const wchar_t* cls, const std::wstring& text, DWORD style, HFONT font, DWORD ex = 0) {
        HWND h = CreateWindowExW(ex, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10,
                                 parent_, nullptr, GetModuleHandleW(nullptr), nullptr);
        SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
        return h;
    }
    Item text(const char* words, HFONT font, bool secondary = false) {
        const std::wstring t = wide(words);
        HWND h = make(L"STATIC", t, SS_LEFT | SS_NOPREFIX, font);
        if (secondary)
            grey.insert(h);
        const SIZE s = extent(font, t);
        return {h, s.cx, s.cy};
    }
    Item wrapped(const char* words, HFONT font, int wide_px, bool secondary = false) {
        const std::wstring t = wide(words);
        HWND h = make(L"STATIC", t, SS_LEFT | SS_NOPREFIX, font);
        if (secondary)
            grey.insert(h);
        return {h, wide_px, wrapped_height(font, t, wide_px)};
    }
    Item button(const char* words, DWORD style = BS_PUSHBUTTON) {
        const std::wstring t = wide(words);
        HWND h = make(L"BUTTON", t, WS_TABSTOP | style, body);
        return {h, std::max(static_cast<int>(extent(body, t).cx) + 24, 75), button_height};
    }
    Item push_like(const char* words, bool on) {
        const std::wstring t = wide(words);
        HWND h = make(L"BUTTON", t, WS_TABSTOP | BS_AUTORADIOBUTTON | BS_PUSHLIKE, body);
        SendMessageW(h, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
        return {h, static_cast<int>(extent(body, t).cx) + 20, button_height};
    }
    Item check(const char* words, bool on, DWORD kind = BS_AUTOCHECKBOX) {
        const std::wstring t = wide(words);
        HWND h = make(L"BUTTON", t, WS_TABSTOP | kind, body);
        SendMessageW(h, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
        return {h, static_cast<int>(extent(body, t).cx) + 24, check_height};
    }
    Item combo(const char* words, const wchar_t* spoken) {
        const std::wstring t = wide(words);
        HWND h = make(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, body);
        SendMessageW(h, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(t.c_str()));
        SendMessageW(h, CB_SETCURSEL, 0, 0);
        SetWindowTextW(h, spoken); // The name UI Automation reads.
        RECT r;
        GetWindowRect(h, &r);
        return {h, static_cast<int>(extent(body, t).cx) + 36, r.bottom - r.top};
    }
    // A typed value and an up-down control beside it.
    std::vector<Item> number(const char* value, int box_wide, const wchar_t* spoken) {
        HWND edit = make(L"EDIT", wide(value), WS_TABSTOP | ES_RIGHT | ES_AUTOHSCROLL, body,
                         WS_EX_CLIENTEDGE);
        SetWindowTextW(edit, wide(value).c_str());
        HWND arrows = make(UPDOWN_CLASSW, L"", UDS_ARROWKEYS, body);
        SetWindowTextW(arrows, spoken);
        named_.insert(edit);
        return {{edit, box_wide, box_height}, {arrows, 16, box_height}};
    }

    void row(const std::string& section, const std::string& name, std::vector<Item> items,
             int before, int spacing = 6, int indent = 0) {
        Row r;
        r.section = section;
        r.name = name;
        r.items = std::move(items);
        r.before = before;
        r.spacing = spacing;
        r.indent = indent;
        r.available = wide_ - 2 * indent;
        rows_.push_back(std::move(r));
    }
    void plot_row(const std::string& section, int least) {
        Row r;
        r.section = section;
        r.name = "plot";
        r.plot = true;
        r.before = static_cast<int>(e::gap);
        HWND h = make(L"STATIC", L"", SS_OWNERDRAW, body);
        SetWindowTextW(h, plot_decay ? L"Decay, both inputs" : L"Frequency response, input 1");
        plot = h;
        r.items = {{h, wide_, least}};
        r.available = wide_;
        r.width_matters = false;
        rows_.push_back(std::move(r));
    }
    // A group box round the rows added since `first`.
    void box(std::size_t first) {
        boxes_.push_back({first, rows_.size()});
    }
    std::size_t mark() const {
        return rows_.size();
    }

    // Lays the rows out from `top`, giving the plot what `height` leaves; returns the least height.
    int lay_out(int top, int height) {
        const auto total = [&](int plot_h) {
            int y = top;
            for (std::size_t i = 0; i < rows_.size(); ++i) {
                y += rows_[i].before + box_top(i);
                int h = 0;
                for (const Item& it : rows_[i].items)
                    h = std::max(h, rows_[i].plot ? plot_h : it.h);
                y += h + box_bottom(i);
            }
            return y + static_cast<int>(e::margin_vertical);
        };
        const int least_plot = rows_.empty() ? 0 : plot_least();
        const int least = total(least_plot);
        const int plot_h = least_plot + std::max(0, height - least);
        int y = top;
        section_heights_.clear();
        widths_.clear();
        for (std::size_t i = 0; i < rows_.size(); ++i) {
            Row& r = rows_[i];
            const int start = y;
            y += r.before + box_top(i);
            int h = 0;
            for (const Item& it : r.items)
                h = std::max(h, r.plot ? plot_h : it.h);
            int natural = 0;
            for (const Item& it : r.items)
                natural += it.w + (natural ? r.spacing : 0);
            r.available = wide_ - 2 * r.indent;
            if (r.width_matters)
                widths_.push_back({r.name, natural, r.available});
            // Left to right, the items after a `right` one at the row's end.
            int x = left_ + r.indent;
            int tail = 0;
            bool pushing = false;
            for (const Item& it : r.items) {
                if (it.right)
                    pushing = true;
                if (pushing)
                    tail += it.w + r.spacing;
            }
            pushing = false;
            for (const Item& it : r.items) {
                if (it.right && !pushing) {
                    pushing = true;
                    x = std::max(x, left_ + r.indent + r.available - tail + r.spacing);
                }
                const int ih = r.plot ? plot_h : it.h;
                SetWindowPos(it.hwnd, nullptr, x, y + (h - ih) / 2, it.w, ih,
                             SWP_NOZORDER | SWP_NOACTIVATE);
                x += it.w + r.spacing;
            }
            y += h + box_bottom(i);
            section_heights_[r.section] += y - start;
        }
        for (const auto& [first, end] : boxes_) {
            RECT a, b;
            GetWindowRect(rows_[first].items.front().hwnd, &a);
            GetWindowRect(rows_[end - 1].items.front().hwnd, &b);
            POINT p{a.left, a.top}, q{b.left, b.bottom};
            ScreenToClient(parent_, &p);
            ScreenToClient(parent_, &q);
            HWND frame = make(L"BUTTON", L"", BS_GROUPBOX, body);
            SetWindowPos(frame, HWND_BOTTOM, left_, p.y - 12, wide_, q.y - p.y + 18,
                         SWP_NOACTIVATE);
        }
        return least;
    }
    int plot_least() const {
        return static_cast<int>(e::plot_least + e::axis_bottom);
    }
    int plot_height() const {
        RECT r;
        GetWindowRect(plot, &r);
        return r.bottom - r.top - static_cast<int>(e::axis_bottom);
    }

    struct Width {
        std::string name;
        int natural, available;
    };
    std::vector<Width> widths_;
    std::vector<std::pair<std::string, int>> sections_in_order() const {
        std::vector<std::pair<std::string, int>> out;
        for (const Row& r : rows_)
            if (out.empty() || out.back().first != r.section)
                out.push_back({r.section, section_heights_.at(r.section)});
        return out;
    }
    std::set<HWND> named_;

  private:
    int box_top(std::size_t i) const {
        for (const auto& [first, end] : boxes_)
            if (i == first)
                return 12;
        return 0;
    }
    int box_bottom(std::size_t i) const {
        for (const auto& [first, end] : boxes_)
            if (i + 1 == end)
                return 8;
        return 0;
    }
    HWND parent_;
    int left_, wide_;
    std::vector<Row> rows_;
    std::vector<std::pair<std::size_t, std::size_t>> boxes_;
    std::map<std::string, int> section_heights_;
};

double lowpass(double f, double corner) {
    return 1.0 / (1.0 + std::pow(f / corner, 4.0));
}

void draw_plot(const DRAWITEMSTRUCT& d) {
    const HDC dc = d.hDC;
    RECT all = d.rcItem;
    FillRect(dc, &all, GetSysColorBrush(COLOR_BTNFACE));
    RECT area{all.left + static_cast<int>(e::axis_left), all.top, all.right - 1,
              all.bottom - static_cast<int>(e::axis_bottom)};
    FillRect(dc, &area, GetSysColorBrush(COLOR_WINDOW));
    const int w = area.right - area.left, h = area.bottom - area.top;
    HPEN grid = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_3DLIGHT));
    HGDIOBJ old = SelectObject(dc, grid);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, small_font);
    SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
    const auto label = [&](int x, int y, const std::wstring& t, UINT align) {
        RECT r{x - 40, y, x + 40, y + 14};
        if (align == DT_RIGHT)
            r = {x - 80, y - 7, x, y + 7};
        DrawTextW(dc, t.c_str(), -1, &r, align | DT_SINGLELINE | DT_NOPREFIX);
    };
    if (plot_decay) {
        for (int s = 0; s <= 4; ++s) {
            const int x = area.left + w * s / 4;
            MoveToEx(dc, x, area.top, nullptr);
            LineTo(dc, x, area.bottom);
            label(x, area.bottom + 1, std::to_wstring(s) + L" s", DT_CENTER);
        }
        for (int db = 0; db >= -60; db -= 10) {
            const int y = area.top + h * -db / 60;
            MoveToEx(dc, area.left, y, nullptr);
            LineTo(dc, area.right, y);
            label(area.left - 3, y, std::to_wstring(db), DT_RIGHT);
        }
        const double times[] = {3.1, 2.9, 2.6, 2.2, 1.9, 1.5, 1.1};
        for (int band = 0; band < 7; ++band) {
            HPEN pen = CreatePen(PS_SOLID, 2, RGB(20 + band * 25, 70 + band * 20, 160 + band * 12));
            SelectObject(dc, pen);
            MoveToEx(dc, area.left, area.top, nullptr);
            LineTo(dc, area.left + static_cast<int>(w * times[band] / 4), area.bottom);
            SelectObject(dc, grid);
            DeleteObject(pen);
        }
    } else {
        const double lines[] = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
        const wchar_t* names[] = {L"20", L"50", L"100", L"200", L"500",
                                  L"1k", L"2k", L"5k",  L"10k", L"20k Hz"};
        for (int i = 0; i < 10; ++i) {
            const int x = area.left + static_cast<int>(w * std::log10(lines[i] / 20) / 3);
            MoveToEx(dc, x, area.top, nullptr);
            LineTo(dc, x, area.bottom);
            label(x, area.bottom + 1, names[i], i == 9 ? DT_RIGHT : DT_CENTER);
        }
        for (int db = 6; db >= -30; db -= 6) {
            const int y = area.top + static_cast<int>(h * (6.0 - db) / 36);
            MoveToEx(dc, area.left, y, nullptr);
            LineTo(dc, area.right, y);
            label(area.left - 3, y, (db > 0 ? L"+" : L"") + std::to_wstring(db), DT_RIGHT);
        }
        const COLORREF colours[] = {GetSysColor(COLOR_HIGHLIGHT), RGB(202, 80, 16),
                                    RGB(16, 124, 16)};
        for (int pass = 0; pass < (plot_compared ? 2 : 1); ++pass)
            for (int sp = 0; sp < 3; ++sp) {
                HPEN pen = CreatePen(pass ? PS_DASH : PS_SOLID,
                                     pass ? 1 : (sp == plot_selected ? 2 : 1), colours[sp]);
                SelectObject(dc, pen);
                for (int i = 0; i <= 160; ++i) {
                    const double f = 20 * std::pow(10.0, 3.0 * i / 160);
                    double level = sp == 0 ? 20 * std::log10(lowpass(f, 300))
                                   : sp == 1
                                       ? 20 * std::log10(lowpass(300, f) * lowpass(f, 3000)) - 1
                                       : 20 * std::log10(lowpass(3000, f)) - 2;
                    level = std::max(-30.0, level - 3.0 - (pass ? 0.0 : 0.8));
                    const int x = area.left + w * i / 160;
                    const int y = area.top + static_cast<int>(h * (6.0 - level) / 36);
                    if (i == 0)
                        MoveToEx(dc, x, y, nullptr);
                    else
                        LineTo(dc, x, y);
                }
                SelectObject(dc, grid);
                DeleteObject(pen);
            }
    }
    SelectObject(dc, old);
    DeleteObject(grid);
    FrameRect(dc, &area, GetSysColorBrush(COLOR_3DSHADOW));
}

LRESULT CALLBACK window_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_DRAWITEM: {
        const auto* d = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
        if (d->hwndItem == plot) {
            draw_plot(*d);
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLORSTATIC: {
        const HDC dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc, GetSysColor(grey.count(reinterpret_cast<HWND>(lp)) ? COLOR_GRAYTEXT
                                                                            : COLOR_WINDOWTEXT));
        SetBkColor(dc, GetSysColor(COLOR_WINDOW));
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    }
    default:
        break;
    }
    return DefWindowProcW(w, m, wp, lp);
}

void keep_picture(HWND window, const fs::path& file) {
    RECT r;
    GetClientRect(window, &r);
    const int w = r.right, h = r.bottom;
    const HDC screen = GetDC(nullptr);
    const HDC dc = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    const HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    const HGDIOBJ old = SelectObject(dc, bitmap);
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll && GetProcAddress(ntdll, "wine_get_version")) {
        // Wine's PrintWindow draws no child windows.
        const HDC window_dc = GetDC(window);
        BitBlt(dc, 0, 0, w, h, window_dc, 0, 0, SRCCOPY);
        ReleaseDC(window, window_dc);
    } else {
        PrintWindow(window, dc, PW_CLIENTONLY | 2 /* PW_RENDERFULLCONTENT */);
    }
    GdiFlush();
    BITMAPFILEHEADER header{};
    header.bfType = 0x4D42;
    header.bfOffBits = sizeof header + sizeof info.bmiHeader;
    const auto size = static_cast<DWORD>(w) * static_cast<DWORD>(h) * 4;
    header.bfSize = header.bfOffBits + size;
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(&header), sizeof header);
    out.write(reinterpret_cast<const char*>(&info.bmiHeader), sizeof info.bmiHeader);
    out.write(static_cast<const char*>(pixels), size);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
}

struct Rgb {
    double r, g, b;
};
double luminance(COLORREF c) {
    const auto lin = [](double v) {
        v /= 255;
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(GetRValue(c)) + 0.7152 * lin(GetGValue(c)) + 0.0722 * lin(GetBValue(c));
}
double contrast(COLORREF a, COLORREF b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// Builds one mock-up's window; returns its report rows.
// `squeeze` 1: the finding compact; 2: the exceptions collapsed too, as on
// macOS. `fits` says whether the window fits its height and width.
std::string probe(const e::Scenario& s, const fs::path& folder, int squeeze, bool& fits) {
    grey.clear();
    plot_decay = s.decay;
    plot_compared = s.question != nullptr;
    plot_selected = s.selected == 4 ? 2 : 0;
    const int column = s.table ? static_cast<int>(e::left_column_960) : s.width;
    const int left = static_cast<int>(e::margin), wide_px = column - 2 * left;
    RECT frame{0, 0, s.width, s.height};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_CLIPCHILDREN;
    AdjustWindowRectEx(&frame, style, FALSE, 0);
    HWND window = CreateWindowExW(0, L"OptionEProbe", wide(s.id).c_str(), style, 0, 0,
                                  frame.right - frame.left, frame.bottom - frame.top, nullptr,
                                  nullptr, GetModuleHandleW(nullptr), nullptr);
    Probe p(window, left, wide_px);
    const int gap = static_cast<int>(e::gap);

    // 1. Choose Filter, the name and the status.
    Item choose = p.button("Choose Filter", BS_SPLITBUTTON);
    Item name = p.text(s.filter_name, strong);
    Item status = p.text(s.status, body);
    status.right = true;
    p.row("Choose Filter, name, status", "Choose Filter, name, status", {choose, name, status}, 0,
          8);
    if (s.refusal) {
        const std::size_t first = p.mark();
        p.row("refused file", "refused file", {p.wrapped(s.refusal, body, wide_px - 20)}, gap, 6,
              10);
        p.box(first);
    }
    // 2. The comparison, or one filter's sentence.
    if (s.question) {
        Item match = p.check("Match loudness", true);
        match.right = true;
        p.row("comparison", "comparison heading",
              {p.text(s.question, strong), match, p.button("Start Blind Test")}, gap, 10);
        const int half = (wide_px - 8) / 2;
        const auto side = [&](const e::Side& who, bool playing, bool menu) {
            const std::wstring words = wide(who.name) + L"\n" + wide(who.detail);
            HWND h = p.make(L"BUTTON", words,
                            WS_TABSTOP | BS_MULTILINE | BS_LEFT |
                                (menu ? BS_SPLITBUTTON : BS_AUTORADIOBUTTON | BS_PUSHLIKE),
                            body);
            if (playing)
                SendMessageW(h, BM_SETCHECK, BST_CHECKED, 0);
            const int lines = 2 * extent(body, L"Xg").cy;
            return Item{h, half, std::max(button_height, lines + 10)};
        };
        p.row("comparison", "the pair",
              {side(s.playing, true, false), side(s.other, false, s.other_menu)}, 6, 8);
        if (s.keep_buttons)
            p.row("comparison", "Keep Now, Keep Before",
                  {p.button("Keep Now"), p.button("Keep Before")}, 6, 8);
    } else {
        p.row("description", "description", {p.wrapped(s.description, body, wide_px)}, gap);
    }
    // 3. The quiet line, or the exceptions.
    if (s.quiet)
        p.row("quiet line", "quiet line", {p.wrapped(s.quiet, small_font, wide_px, true)}, gap);
    if (s.exception && squeeze >= 2) {
        p.row("exception, collapsed", "exception, collapsed",
              {p.check("Show 1 more that needs attention: C could clip", false)}, gap);
    } else if (s.exception) {
        const std::size_t first = p.mark();
        Item fix = p.button(s.exception_fix);
        p.row("exception", "exception",
              {p.wrapped(s.exception, body, wide_px - 20 - fix.w - 8), fix}, gap + 4, 8, 10);
        p.box(first);
    }
    // 4. The plot.
    {
        std::vector<Item> views;
        for (const char* v : {"Impulse", "Frequency", "Phase", "Decay", "Routing"})
            views.push_back(p.push_like(v, std::string(v) == s.view));
        Item input = p.text("Input", body, true);
        input.right = true;
        views.push_back(input);
        views.push_back(p.combo(s.input, L"Input"));
        p.row("plot", "views and input", views, gap + (s.exception ? 4 : 0), 0);
    }
    if (s.legend > 0) {
        std::vector<Item> legend;
        const std::size_t shown[] = {0, 2, 4};
        for (std::size_t i = 0; i < s.legend; ++i) {
            const e::Speaker& sp = e::speakers[shown[i]];
            const std::string words = std::string(sp.name) + " " + sp.output;
            legend.push_back(
                p.check(words.c_str(), static_cast<int>(i) == plot_selected, BS_AUTORADIOBUTTON));
        }
        if (s.question) {
            const std::string pair = std::string(s.playing.name).substr(0, 1) + " solid, " +
                                     std::string(s.other.name).substr(0, 1) + " dashed";
            Item key = p.text(pair.c_str(), small_font, true);
            key.right = true;
            legend.push_back(key);
        }
        p.row("plot", "legend (selects the speaker)", legend, 6, 10);
    }
    p.plot_row("plot", p.plot_least());
    if (s.show_cursor) {
        Item copy = p.button("Copy Data");
        copy.right = true;
        p.row("plot", "cursor readout",
              {p.wrapped(s.cursor_line, body, wide_px - copy.w - 10), copy}, 6, 10);
    }
    if (!s.decay) {
        Item only = p.check("Filter only", false);
        only.right = true;
        std::vector<Item> caption{p.text(s.caption, small_font, true), only};
        if (s.show_cursor) {
            caption.push_back(p.check("Show cursor", true));
            caption.push_back(p.check("Show smoothing and difference", false));
        } else {
            caption.push_back(p.check("Show plot options", false));
        }
        p.row("plot", "caption", caption, 4, 10);
    }
    // The finding.
    {
        const e::Finding& f = s.finding;
        int before = gap;
        if (f.scope) {
            p.row("finding", "finding's scope", {p.text(f.scope, strong)}, before);
            before = 2;
        }
        const auto line = [&](const char* key, const char* words) {
            p.row("finding", key,
                  {Item{p.text(key, small_font, true).hwnd, 72, extent(small_font, L"Xg").cy},
                   p.wrapped(words, body, wide_px - 78)},
                  before, 6);
            before = 2;
        };
        line("Measured", f.measured);
        if (squeeze >= 1) {
            p.row("finding", "more findings",
                  {p.check(f.more ? "Show Might mean, Try and more" : "Show Might mean and Try",
                           false)},
                  2);
        } else {
            line("Might mean", f.might_mean);
            line("Try", f.try_this);
        }
        if (f.more && squeeze == 0) {
            const std::string more = std::string("Show ") + f.more;
            p.row("finding", "more findings", {p.check(more.c_str(), false)}, 2);
        }
    }
    // 5. The selected speaker.
    if (s.strip) {
        const e::Speaker& sp = e::speakers[s.selected];
        const std::string who = std::string(sp.name) + " · " + sp.output;
        const std::size_t first = p.mark();
        HWND bar = p.make(PROGRESS_CLASSW, L"", PBS_SMOOTH, body);
        SendMessageW(bar, PBM_SETPOS, static_cast<WPARAM>(60 + sp.now_dbfs), 0);
        SetWindowTextW(bar, L"Level now");
        char now[16], peak[64];
        std::snprintf(now, sizeof now, "%.1f", sp.now_dbfs);
        std::snprintf(peak, sizeof peak, "Peak so far %.0f dB below clipping", sp.peak_below);
        // Three lines, as on macOS: the speaker, Mute, Solo and its level
        // now; its peak so far; then Trim, Delay and Polarity.
        Item now_label = p.text("Now", body, true);
        now_label.right = true;
        p.row("selected speaker strip", "speaker strip, first line",
              {p.text("Speaker", body, true), p.combo(who.c_str(), L"Speaker"),
               p.check("Mute", false), p.check("Solo", false), now_label, Item{bar, 40, 10},
               p.text(now, body)},
              gap + 4, 6, 10);
        p.row("selected speaker strip", "peak so far", {p.text(peak, small_font, true)}, 4, 6, 10);
        std::vector<Item> second{p.text("Trim", body, true)};
        for (const Item& i : p.number(sp.trim, 44, L"Trim, decibels"))
            second.push_back(i);
        second.push_back(p.text("dB", body));
        second.push_back(p.text("Delay", body, true));
        for (const Item& i : p.number(sp.delay_ms, 44, L"Delay, milliseconds"))
            second.push_back(i);
        second.push_back(p.text("ms =", body));
        for (const Item& i : p.number(sp.delay_samples, 36, L"Delay, samples"))
            second.push_back(i);
        second.push_back(p.text("samples", body));
        second.push_back(p.combo(sp.polarity, L"Polarity"));
        p.row("selected speaker strip", "speaker strip, third line", second, 4, 6, 10);
        p.box(first);
    }
    // 6. Playback, always at the bottom.
    {
        int before = gap + 6;
        if (s.reverb_playback) {
            std::vector<Item> first{p.text("Gain", body, true)};
            for (const Item& i : p.number("0.0", 44, L"Gain, decibels"))
                first.push_back(i);
            first.push_back(p.text("dB", body));
            first.push_back(p.text("Gain mode", body, true));
            first.push_back(p.combo("Estimated", L"Gain mode"));
            p.row("playback and disclosures", "playback, first line", first, before);
            HWND mix = p.make(TRACKBAR_CLASSW, L"Mix", WS_TABSTOP | TBS_NOTICKS, body);
            p.row("playback and disclosures", "playback, second line",
                  {p.text("Mix", body, true), Item{mix, 160, 26}, p.text("30% reverb", body),
                   p.text("Latency", body, true), p.combo("None", L"Latency"),
                   p.check("Bypass", false)},
                  6);
            std::vector<Item> more;
            if (s.all_speakers)
                more.push_back(p.check("Show all speakers", false));
            more.push_back(p.check("Show technical details", false));
            p.row("playback and disclosures", "disclosures", more, 8, 16);
        } else {
            // Two lines, as on macOS: the level settings, then Latency and
            // Bypass with the disclosures.
            std::vector<Item> first{p.text("Gain", body, true)};
            for (const Item& i : p.number("−3.0", 44, L"Gain, decibels"))
                first.push_back(i);
            for (Item i : {p.text("dB", body), p.text("Gain mode", body, true),
                           p.combo("Manual", L"Gain mode"), p.text("Mix", body, true),
                           p.combo("100%", L"Mix")})
                first.push_back(i);
            p.row("playback and disclosures", "playback, first line", first, before);
            std::vector<Item> second{p.text("Latency", body, true), p.combo("10.7 ms", L"Latency"),
                                     p.check("Bypass", false)};
            bool pushed = false;
            if (s.all_speakers) {
                Item all = p.check("Show all speakers", false);
                all.right = pushed = true;
                second.push_back(all);
            }
            Item details = p.check("Show technical details", false);
            details.right = !pushed;
            second.push_back(details);
            p.row("playback and disclosures", "playback, second line", second, 6, 8);
        }
    }

    // The least height, then the window at its target, or taller when it needs more.
    const int top = static_cast<int>(e::margin_vertical);
    int least = p.lay_out(top, s.height);
    // The speaker table at 960, beside the column.
    int right_least = 0;
    if (s.table) {
        const int x = column + 16, w = s.width - column - 32;
        Probe r(window, x, w);
        Item heading = r.text("Speakers", strong);
        Item reset = r.button("Reset Peaks");
        reset.right = true;
        r.row("speaker table", "speaker table heading", {heading, reset, r.button("Reset…")}, 0, 8);
        r.row("speaker table", "hint",
              {r.wrapped("Select a row to adjust it; its curve is highlighted.", small_font, w,
                         true)},
              6);
        HWND list =
            r.make(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                   body, WS_EX_CLIENTEDGE);
        SetWindowTextW(list, L"Speakers");
        ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_CHECKBOXES);
        const std::pair<const wchar_t*, int> columns[] = {{L"Speaker", 130},
                                                          {L"Now (dBFS)", 70},
                                                          {L"Peak so far", 80},
                                                          {L"Mute", 44},
                                                          {L"Solo", 44}};
        int c = 0;
        for (const auto& [title, width] : columns) {
            LVCOLUMNW col{};
            col.mask = LVCF_TEXT | LVCF_WIDTH;
            col.pszText = const_cast<wchar_t*>(title);
            col.cx = width;
            ListView_InsertColumn(list, c++, &col);
        }
        for (std::size_t i = 0; i < e::speakers.size(); ++i) {
            const e::Speaker& sp = e::speakers[i];
            std::wstring who = wide(sp.name) + L"  " + wide(sp.output);
            LVITEMW item{};
            item.mask = LVIF_TEXT;
            item.iItem = static_cast<int>(i);
            item.pszText = who.data();
            ListView_InsertItem(list, &item);
            wchar_t now[16], peak[16];
            std::swprintf(now, 16, L"%.1f", sp.now_dbfs);
            std::swprintf(peak, 16, L"%.0f dB", sp.peak_below);
            ListView_SetItemText(list, static_cast<int>(i), 1, now);
            ListView_SetItemText(list, static_cast<int>(i), 2, peak);
        }
        SetWindowPos(list, nullptr, 0, 0, w, 400, SWP_NOZORDER | SWP_NOMOVE);
        RECT item_rect{}, header_rect{};
        ListView_GetItemRect(list, 0, &item_rect, LVIR_BOUNDS);
        GetWindowRect(ListView_GetHeader(list), &header_rect);
        const int list_h =
            (header_rect.bottom - header_rect.top) +
            static_cast<int>(e::speakers.size()) * (item_rect.bottom - item_rect.top) + 6;
        r.row("speaker table", "table", {Item{list, w, list_h}}, 8);
        const std::size_t first = r.mark();
        r.row("speaker table", "Adjust Left treble", {r.text("Adjust Left treble", strong)}, 8, 6,
              10);
        std::vector<Item> edit{r.text("Trim", body, true)};
        for (const Item& i : r.number("−2.0", 44, L"Trim, decibels"))
            edit.push_back(i);
        edit.push_back(r.text("dB", body));
        edit.push_back(r.text("Delay", body, true));
        for (const Item& i : r.number("0.45", 44, L"Delay, milliseconds"))
            edit.push_back(i);
        edit.push_back(r.text("ms =", body));
        for (const Item& i : r.number("22", 36, L"Delay, samples"))
            edit.push_back(i);
        r.row("speaker table", "speaker editor, first line", edit, 6, 6, 10);
        r.row("speaker table", "speaker editor, second line",
              {r.combo("Inverted", L"Polarity"), r.check("Mute", false), r.check("Solo", false)}, 6,
              8, 10);
        r.box(first);
        right_least = r.lay_out(top, s.height);
        for (const auto& wdt : r.widths_)
            p.widths_.push_back(wdt);
    }
    least = std::max(least, right_least);
    const int height = std::max(s.height, least);
    if (height != s.height) {
        p.lay_out(top, height);
        RECT grow{0, 0, s.width, height};
        AdjustWindowRectEx(&grow, style, FALSE, 0);
        SetWindowPos(window, nullptr, 0, 0, grow.right - grow.left, grow.bottom - grow.top,
                     SWP_NOZORDER | SWP_NOMOVE);
    }
    ShowWindow(window, SW_SHOWNOACTIVATE);
    UpdateWindow(window);
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    keep_picture(window, folder / (std::string(s.id) + "-windows.bmp"));

    std::ostringstream detail, summary;
    std::string too_wide;
    detail << "\n## " << s.id << " (" << s.width << " x " << s.height << "): " << s.what
           << "\n\n| Section | Height |\n| --- | --- |\n";
    for (const auto& [section, h] : p.sections_in_order())
        detail << "| " << section << " | " << h << " |\n";
    detail << "\n| Row | Natural width | Width it has |\n| --- | --- | --- |\n";
    for (const auto& wdt : p.widths_) {
        detail << "| " << wdt.name << " | " << wdt.natural << " | " << wdt.available << " |\n";
        if (wdt.natural > wdt.available)
            too_wide += (too_wide.empty() ? "" : ", ") + wdt.name + " (" +
                        std::to_string(wdt.natural) + ")";
    }
    // Every control has a name UI Automation can read: its text, or the
    // name set above for a box, list, bar or up-down control.
    int named = 0;
    std::vector<std::string> unnamed;
    std::pair<int*, std::vector<std::string>*> counts(&named, &unnamed);
    EnumChildWindows(
        window,
        [](HWND child, LPARAM out) -> BOOL {
            auto* pair = reinterpret_cast<std::pair<int*, std::vector<std::string>*>*>(out);
            wchar_t cls[64]{};
            GetClassNameW(child, cls, 64);
            const std::wstring kind(cls);
            if (kind == L"Static" || kind == L"STATIC")
                return TRUE;
            LONG style = GetWindowLongW(child, GWL_STYLE);
            if (kind == L"Button" && (style & BS_TYPEMASK) == BS_GROUPBOX)
                return TRUE;
            if (GetWindowTextLengthW(child) > 0)
                ++*pair->first;
            else {
                char name[64]{};
                WideCharToMultiByte(CP_UTF8, 0, cls, -1, name, 64, nullptr, nullptr);
                pair->second->push_back(name);
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&counts));
    detail << "\nAccessibility: " << named << " controls named";
    if (unnamed.empty())
        detail << ", none without a name.\n";
    for (const std::string& u : unnamed)
        detail << "; no name: " << u;
    if (!unnamed.empty())
        detail << "\n";
    const char* shorter[] = {"no", "finding compact", "finding compact, exceptions collapsed"};
    summary << "| " << s.id << " | " << s.width << " x " << s.height << " | " << least << " | "
            << p.plot_height() << (least > s.height ? " (does not fit)" : "") << " | "
            << shorter[squeeze] << " | " << (too_wide.empty() ? "none" : too_wide) << " |\n";
    fits = least <= s.height && too_wide.empty();
    DestroyWindow(window);
    return summary.str() + '\x1f' + detail.str();
}

} // namespace

int main(int argc, char** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX controls{sizeof controls, ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES |
                                                       ICC_UPDOWN_CLASS | ICC_PROGRESS_CLASS |
                                                       ICC_BAR_CLASSES};
    InitCommonControlsEx(&controls);
    const fs::path folder = argc > 1 ? fs::path(argv[1]) : fs::path("option-e");
    fs::create_directories(folder);
    WNDCLASSEXW c{};
    c.cbSize = sizeof c;
    c.lpfnWndProc = window_proc;
    c.hInstance = GetModuleHandleW(nullptr);
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    c.lpszClassName = L"OptionEProbe";
    RegisterClassExW(&c);
    // The system's message font at 96 DPI, as the Windows window makes it.
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    LOGFONTW base{};
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, 96))
        base = metrics.lfMessageFont;
    else {
        base.lfHeight = -12;
        wcscpy_s(base.lfFaceName, LF_FACESIZE, L"Segoe UI");
    }
    body = CreateFontIndirectW(&base);
    LOGFONTW font = base;
    font.lfHeight = static_cast<LONG>(std::lround(base.lfHeight * 11.0 / 12));
    small_font = CreateFontIndirectW(&font);
    font = base;
    font.lfWeight = FW_SEMIBOLD;
    strong = CreateFontIndirectW(&font);
    measure = CreateCompatibleDC(nullptr);
    char face[LF_FACESIZE * 3]{};
    WideCharToMultiByte(CP_UTF8, 0, base.lfFaceName, -1, face, sizeof face, nullptr, nullptr);

    std::ostringstream report, details;
    report << "# Option E with Windows' standard controls (PLUG-101, step 0)\n\n"
           << "Message font " << face << ", " << -base.lfHeight << " px at 96 DPI (system DPI "
           << GetDpiForSystem() << "); margins " << e::margin << " at the sides and "
           << e::margin_vertical << " above and below, gaps " << e::gap
           << "; the plot's curves at least " << e::plot_least << ".\n\n"
           << "| Mock-up | Size | Needs (plot at least) | Plot's curves at the size | Made "
              "shorter | Rows too wide |\n| --- | --- | --- | --- | --- | --- |\n";
    int failures = 0;
    for (const e::Scenario& s : e::scenarios) {
        // As designed; then, while it does not fit, shorter (as on macOS).
        bool fits = false;
        std::string both;
        for (int squeeze = 0; squeeze <= 2 && !fits; ++squeeze)
            both = probe(s, folder, squeeze, fits);
        if (!fits)
            ++failures;
        const auto split = both.find('\x1f');
        report << both.substr(0, split);
        details << both.substr(split + 1);
    }
    report << "\n## Contrast (WCAG: text 4.5:1, small text and curves 3:1 at least)\n\n"
           << "| Colour | On | Ratio |\n| --- | --- | --- |\n";
    const struct {
        const char* name;
        COLORREF fore, back;
        const char* on;
    } pairs[] = {
        {"Window text", GetSysColor(COLOR_WINDOWTEXT), GetSysColor(COLOR_WINDOW), "window"},
        {"Grey text (COLOR_GRAYTEXT)", GetSysColor(COLOR_GRAYTEXT), GetSysColor(COLOR_WINDOW),
         "window"},
        {"Selected text", GetSysColor(COLOR_HIGHLIGHTTEXT), GetSysColor(COLOR_HIGHLIGHT),
         "highlight"},
        {"Curve 1 (highlight)", GetSysColor(COLOR_HIGHLIGHT), GetSysColor(COLOR_WINDOW), "plot"},
        {"Curve 2 (orange)", RGB(202, 80, 16), GetSysColor(COLOR_WINDOW), "plot"},
        {"Curve 3 (green)", RGB(16, 124, 16), GetSysColor(COLOR_WINDOW), "plot"},
    };
    for (const auto& pr : pairs) {
        char ratio[32];
        std::snprintf(ratio, sizeof ratio, "%.1f:1", contrast(pr.fore, pr.back));
        report << "| " << pr.name << " | " << pr.on << " | " << ratio << " |\n";
    }
    report << details.str();
    std::ofstream(folder / "sizes-windows.md") << report.str();
    std::fputs(report.str().c_str(), stdout);
    std::printf("\n%d of %zu mock-ups need more room than their target; pictures and "
                "sizes-windows.md in %s\n",
                failures, e::scenarios.size(), folder.string().c_str());
    return 0;
}
