// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-101, step 0 of the filter banks plan
// (docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-window):
// jrp's Option E window laid out with Windows' standard controls, at the
// sizes Convolver's Windows window gives them (buttons 23 units of 1/96
// inch, boxes 21, check boxes 17, the system's message font), for each
// mock-up in option_e_content.hpp, at 100%, 125%, 150% and 200% display
// scaling. As the macOS probe (option_e_probe.mm), it reports the height
// each window needs with the plot at its least against its target and how
// it splits between the regions that stay in view and the middle that would
// scroll, each row's natural width against the width it has, every
// control's accessible name as Microsoft Active Accessibility reads it, and
// the contrast of the system colours it draws with; it keeps a picture of
// each window (a .bmp) and exits with 1 when a mock-up meant to fit does
// not. The Windows window has no dark theme (Win32's standard controls have
// no supported one). A design tool, not a test of the plug-in.
//
//   option_e_probe_win.exe option-e
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "option_e_content.hpp"
#include <windows.h>

#include <commctrl.h>
// PROPID_ACC_NAME is defined in this file, its only one.
#include <initguid.h>

#include <oleacc.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#if defined(_MSC_VER)
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "oleacc.lib")
#pragma comment(                                                                                   \
    linker,                                                                                        \
    "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

namespace e = option_e;

// The interfaces' identities, spelled here so that the probe links the same
// with every toolchain's libraries.
constexpr GUID accessible_iid{
    0x618736e0, 0x3c3d, 0x11cf, {0x81, 0x0c, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
constexpr GUID prop_services_clsid{
    0xb5f8350b, 0x0548, 0x48b1, {0xa6, 0xee, 0x88, 0xbd, 0x00, 0xb4, 0xa5, 0xe7}};
constexpr GUID prop_services_iid{
    0x6e26e776, 0x04f0, 0x495d, {0x80, 0xe4, 0x33, 0x30, 0x35, 0x2e, 0x31, 0x69}};
namespace fs = std::filesystem;

namespace {

std::wstring wide(const char* utf8) {
    if (!utf8 || !*utf8)
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out.data(), n);
    out.resize(static_cast<std::size_t>(n - 1));
    return out;
}
std::wstring wide(const std::string& utf8) {
    return wide(utf8.c_str());
}
std::string narrow(const std::wstring& text) {
    if (text.empty())
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), n, nullptr, nullptr);
    out.resize(static_cast<std::size_t>(n - 1));
    return out;
}

// The display scaling being laid out: every size in 1/96 inch is
// multiplied by it, and the fonts are made at it.
double scale = 1.0;
int px(double units) {
    return static_cast<int>(std::lround(units * scale));
}

HFONT body = nullptr, small_font = nullptr, strong = nullptr, figures = nullptr;
HDC measure = nullptr;
IAccPropServices* annotations = nullptr;

// What the window procedure draws: secondary text, the plot and the
// difference strip, the playing side, the legend's swatches.
enum class Drawn { plot, difference, playing, swatch, bounded };
struct Drawing {
    Drawn kind;
    std::size_t index = 0; // A swatch's legend entry.
    std::wstring first, second;
    HFONT font = nullptr; // Bounded words' font.
};
std::set<HWND> grey;
// The legend's swatches, which the window draws inside each radio button:
// the probe draws them beside it, and leaves them out of the names.
std::set<HWND> unspoken;
std::map<HWND, Drawing> drawn;
const e::Scenario* current = nullptr;

const COLORREF curve_colours[] = {0, RGB(202, 80, 16), RGB(16, 124, 16)};
COLORREF curve_colour(std::size_t i) {
    return i == 0 ? GetSysColor(COLOR_HIGHLIGHT) : curve_colours[i];
}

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
// `text` cut short in the middle, with an ellipsis, to fit `most` pixels.
std::wstring fit_middle(HFONT font, const std::wstring& text, int most) {
    if (extent(font, text).cx <= most)
        return text;
    std::size_t keep = text.size();
    std::wstring out;
    do {
        --keep;
        const std::size_t head = (keep + 1) / 2, tail = keep / 2;
        out = text.substr(0, head) + L"…" + text.substr(text.size() - tail);
    } while (keep > 0 && extent(font, out).cx > most);
    return out;
}
int line_height(HFONT font) {
    return extent(font, L"Xg").cy;
}

struct Item {
    HWND hwnd = nullptr;
    int w = 0, h = 0;
    bool right = false; // This and what follows are pushed to the row's end.
    int at = -1;        // Placed this far from the row's start, when set.
};
struct Row {
    std::string name;
    std::string section;
    int region = 1; // 0 top, 1 the workspace, 2 playback, 3 Speakers beside.
    std::vector<Item> items;
    int spacing = 6;
    int before = 0;    // Space above the row.
    int indent = 0;    // Inside a box.
    bool flex = false; // Takes the height left, down to the least.
    bool width_matters = true;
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
    // An accessible name set by dynamic annotation, for a control with no
    // visible label before it.
    static void name(HWND h, const std::wstring& spoken) {
        if (annotations)
            annotations->SetHwndPropStr(h, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF,
                                        PROPID_ACC_NAME, spoken.c_str());
    }
    static Item named(Item i, const std::wstring& spoken) {
        name(i.hwnd, spoken);
        return i;
    }
    Item text(const std::wstring& t, HFONT font, bool secondary = false, DWORD style = SS_LEFT) {
        HWND h = make(L"STATIC", t, style | SS_NOPREFIX, font);
        if (secondary)
            grey.insert(h);
        const SIZE s = extent(font, t);
        return {h, s.cx, s.cy};
    }
    Item text(const char* words, HFONT font, bool secondary = false) {
        return text(wide(words), font, secondary);
    }
    // A label of `w` with its words at the right, as a form's labels.
    Item label(const char* words, int w) {
        Item i = text(wide(words), body, true, SS_RIGHT);
        i.w = w;
        return i;
    }
    // Words cut short with an ellipsis where they do not fit `most`.
    Item clipped(const std::wstring& t, HFONT font, int most) {
        Item i = text(t, font, false, SS_LEFT | SS_ENDELLIPSIS);
        i.w = std::min(i.w, most);
        return i;
    }
    Item wrapped(const char* words, HFONT font, int wide_px, bool secondary = false) {
        const std::wstring t = wide(words);
        HWND h = make(L"STATIC", t, SS_LEFT | SS_NOPREFIX, font);
        if (secondary)
            grey.insert(h);
        return {h, wide_px, wrapped_height(font, t, wide_px)};
    }
    // Words wrapped to `wide_px` in at most `lines` lines, the last ending
    // in an ellipsis when they need more; read whole by name.
    Item bounded(const char* words, HFONT font, int wide_px, int lines) {
        // A Win32 label cannot both wrap and end in an ellipsis, so the
        // window draws these words itself, whole lines then an ellipsis.
        const std::wstring t = wide(words);
        std::wstring most = L"X";
        for (int i = 1; i < lines; ++i)
            most += L"\nX";
        const int h =
            std::min(wrapped_height(font, t, wide_px), wrapped_height(font, most, wide_px));
        return owner_drawn({Drawn::bounded, 0, t, {}, font}, wide_px, h, t);
    }
    Item button(const std::wstring& t, DWORD style = BS_PUSHBUTTON) {
        HWND h = make(L"BUTTON", t, WS_TABSTOP | style, body);
        return {h, std::max(static_cast<int>(extent(body, t).cx) + px(24), px(75)), px(23)};
    }
    Item button(const char* words, DWORD style = BS_PUSHBUTTON) {
        return button(wide(words), style);
    }
    Item push_like(const char* words, bool on, DWORD kind = BS_AUTORADIOBUTTON) {
        const std::wstring t = wide(words);
        HWND h = make(L"BUTTON", t, WS_TABSTOP | kind | BS_PUSHLIKE, body);
        SendMessageW(h, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
        return {h, static_cast<int>(extent(body, t).cx) + px(20), px(23)};
    }
    Item check(const std::wstring& t, bool on, DWORD kind = BS_AUTOCHECKBOX) {
        HWND h = make(L"BUTTON", t, WS_TABSTOP | kind, body);
        SendMessageW(h, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
        return {h, static_cast<int>(extent(body, t).cx) + px(24), px(17)};
    }
    Item check(const char* words, bool on, DWORD kind = BS_AUTOCHECKBOX) {
        return check(wide(words), on, kind);
    }
    // A drop-down list holding `items`, showing `shown`: as wide as its
    // widest item, as a real one, up to `most`.
    Item combo(const std::wstring& shown, const std::vector<std::wstring>& items,
               int most = 100000) {
        HWND h = make(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, body);
        int widest = static_cast<int>(extent(body, shown).cx);
        bool found = false;
        for (const std::wstring& item : items) {
            SendMessageW(h, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
            widest = std::max(widest, static_cast<int>(extent(body, item).cx));
            found = found || item == shown;
        }
        if (!found)
            SendMessageW(h, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(shown.c_str()));
        SendMessageW(h, CB_SELECTSTRING, static_cast<WPARAM>(-1),
                     reinterpret_cast<LPARAM>(shown.c_str()));
        RECT r;
        GetWindowRect(h, &r);
        return {h, std::min(widest + px(36), most), r.bottom - r.top};
    }
    Item combo(const char* shown, const std::vector<std::wstring>& items, int most = 100000) {
        return combo(wide(shown), items, most);
    }
    // A typed value and an up-down control beside it.
    std::vector<Item> number(const char* value, int box_wide, const std::wstring& spoken) {
        HWND edit = make(L"EDIT", wide(value), WS_TABSTOP | ES_RIGHT | ES_AUTOHSCROLL, body,
                         WS_EX_CLIENTEDGE);
        HWND arrows = make(UPDOWN_CLASSW, L"", UDS_ARROWKEYS, body);
        name(edit, spoken);
        name(arrows, spoken + L", step");
        return {{edit, box_wide, px(21)}, {arrows, px(16), px(21)}};
    }
    Item edit(const std::wstring& value, int w) {
        HWND h =
            make(L"EDIT", value, WS_TABSTOP | ES_RIGHT | ES_AUTOHSCROLL, body, WS_EX_CLIENTEDGE);
        return {h, w, px(21)};
    }
    Item slider(int position, int w, const std::wstring& spoken, bool enabled = true) {
        HWND h = make(TRACKBAR_CLASSW, L"", WS_TABSTOP | TBS_NOTICKS, body);
        SendMessageW(h, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
        SendMessageW(h, TBM_SETPOS, TRUE, position);
        EnableWindow(h, enabled);
        name(h, spoken);
        return {h, w, px(24)};
    }
    Item bar(double dbfs, const std::wstring& spoken) {
        HWND h = make(PROGRESS_CLASSW, L"", PBS_SMOOTH, body);
        SendMessageW(h, PBM_SETPOS, static_cast<WPARAM>(60 + dbfs), 0);
        name(h, spoken);
        return {h, px(48), px(10)};
    }
    Item owner_drawn(Drawing what, int w, int h, const std::wstring& spoken) {
        HWND hwnd = make(L"STATIC", spoken, SS_OWNERDRAW, body);
        drawn[hwnd] = std::move(what);
        name(hwnd, spoken);
        return {hwnd, w, h};
    }
    Item icon(e::Tone tone) {
        HWND h = make(L"STATIC", L"", SS_ICON | SS_REALSIZEIMAGE, body);
        HICON picture = nullptr;
        const wchar_t* which = tone == e::Tone::error     ? IDI_ERROR
                               : tone == e::Tone::warning ? IDI_WARNING
                                                          : IDI_INFORMATION;
        LoadIconWithScaleDown(nullptr, which, px(16), px(16), &picture);
        SendMessageW(h, STM_SETICON, reinterpret_cast<WPARAM>(picture), 0);
        name(h, tone == e::Tone::info ? L"Note" : L"Needs attention");
        return {h, px(16), px(16)};
    }

    void row(const std::string& section, int region, const std::string& name,
             std::vector<Item> items, int before, int spacing = 6, int indent = 0,
             bool width_matters = true) {
        Row r;
        r.section = section;
        r.region = region;
        r.name = name;
        r.items = std::move(items);
        r.before = before;
        r.spacing = spacing;
        r.indent = indent;
        r.width_matters = width_matters;
        rows_.push_back(std::move(r));
    }
    // The row that takes the height left: the plot, the speakers' table
    // or the technical details, down to `least`.
    void flex_row(const std::string& section, int region, const std::string& name, const Item& item,
                  int least, int before) {
        Row r;
        r.section = section;
        r.region = region;
        r.name = name;
        r.flex = true;
        r.before = before;
        r.items = {item};
        r.width_matters = false;
        rows_.push_back(std::move(r));
        flex_ = item.hwnd;
        flex_least_ = least;
    }
    // A group box round the rows added since `first`.
    void box(std::size_t first) {
        boxes_.push_back({first, rows_.size()});
    }
    std::size_t mark() const {
        return rows_.size();
    }

    // Lays the rows out from `top`, giving the plot what `height` leaves;
    // returns the least height.
    int lay_out(int top, int height) {
        const auto total = [&](int plot_h) {
            int y = top;
            for (std::size_t i = 0; i < rows_.size(); ++i) {
                y += rows_[i].before + box_top(i);
                int h = 0;
                for (const Item& it : rows_[i].items)
                    h = std::max(h, rows_[i].flex ? plot_h : it.h);
                y += h + box_bottom(i);
            }
            return y + px(e::margin_vertical);
        };
        const int least_plot = flex_ ? flex_least_ : 0;
        const int least = total(least_plot);
        const int plot_h = least_plot + std::max(0, height - least);
        int y = top;
        sections_.clear();
        widths_ = fixed_; // Controls given a set width, then the rows.
        region_[0] = top;
        region_[1] = 0;
        region_[2] = px(e::margin_vertical);
        region_[3] = 0;
        for (std::size_t i = 0; i < rows_.size(); ++i) {
            Row& r = rows_[i];
            const int start = y;
            y += r.before + box_top(i);
            int h = 0;
            for (const Item& it : r.items)
                h = std::max(h, r.flex ? plot_h : it.h);
            const int available = wide_ - 2 * r.indent;
            int natural = 0;
            for (const Item& it : r.items)
                natural += it.w + (natural ? r.spacing : 0);
            for (const Item& it : r.items)
                if (it.at >= 0)
                    natural = std::max(natural, it.at + it.w);
            if (r.width_matters)
                widths_.push_back({r.name, natural, available});
            // Left to right, the items after a `right` one at the row's end.
            int tail = 0;
            bool pushing = false;
            for (const Item& it : r.items) {
                if (it.right)
                    pushing = true;
                if (pushing)
                    tail += it.w + r.spacing;
            }
            pushing = false;
            int x = left_ + r.indent;
            for (const Item& it : r.items) {
                if (it.right && !pushing) {
                    pushing = true;
                    x = std::max(x, left_ + r.indent + available - tail + r.spacing);
                }
                if (it.at >= 0)
                    x = left_ + r.indent + it.at;
                const int ih = r.flex ? plot_h : it.h;
                SetWindowPos(it.hwnd, nullptr, x, y + (h - ih) / 2, it.w, ih,
                             SWP_NOZORDER | SWP_NOACTIVATE);
                x += it.w + r.spacing;
            }
            y += h + box_bottom(i);
            const int used = y - start - (r.flex ? plot_h - least_plot : 0);
            if (sections_.empty() || sections_.back().first != r.section)
                sections_.push_back({r.section, 0});
            sections_.back().second += y - start;
            region_[r.region] += used;
        }
        for (const auto& [first, end] : boxes_) {
            RECT a, b;
            GetWindowRect(rows_[first].items.front().hwnd, &a);
            GetWindowRect(rows_[end - 1].items.front().hwnd, &b);
            POINT p{a.left, a.top}, q{b.left, b.bottom};
            ScreenToClient(parent_, &p);
            ScreenToClient(parent_, &q);
            if (!frames_.count(first))
                frames_[first] = make(L"BUTTON", L"", BS_GROUPBOX, body);
            SetWindowPos(frames_[first], HWND_BOTTOM, left_, p.y - px(12), wide_,
                         q.y - p.y + px(18), SWP_NOACTIVATE);
        }
        return least;
    }
    int plot_least() const {
        return px(e::plot_least + e::axis_bottom);
    }
    int flex_height() const {
        RECT r;
        GetWindowRect(flex_, &r);
        return r.bottom - r.top;
    }

    struct Width {
        std::string name;
        int natural, available;
        // Words that may be cut short (in the middle, whole in the
        // accessible name): reported, not a failure.
        bool cuts = false;
    };
    void cut_short(const std::string& name, int natural, int available) {
        cut_.push_back({name, natural, available, true});
    }
    std::vector<Width> cut_;
    std::vector<Width> widths_;
    std::vector<Width> fixed_;
    std::vector<std::pair<std::string, int>> sections_;
    int region_[4] = {0, 0, 0, 0}; // Top, workspace, playback, Speakers beside.

  private:
    int box_top(std::size_t i) const {
        for (const auto& [first, end] : boxes_)
            if (i == first)
                return px(12);
        return 0;
    }
    int box_bottom(std::size_t i) const {
        for (const auto& [first, end] : boxes_)
            if (i + 1 == end)
                return px(8);
        return 0;
    }
    HWND parent_;
    int left_, wide_;
    HWND flex_ = nullptr;
    int flex_least_ = 0;
    std::vector<Row> rows_;
    std::vector<std::pair<std::size_t, std::size_t>> boxes_;
    std::map<std::size_t, HWND> frames_;
};

std::string first_word(const char* words) {
    const std::string all(words);
    return all.substr(0, all.find(' '));
}

void draw_plot(const DRAWITEMSTRUCT& d, bool difference) {
    const e::Scenario& s = *current;
    const HDC dc = d.hDC;
    RECT all = d.rcItem;
    FillRect(dc, &all, GetSysColorBrush(COLOR_WINDOW));
    RECT area{all.left + px(e::axis_left), all.top + 1, all.right - 1,
              all.bottom - (difference ? px(2) : px(e::axis_bottom))};
    const int w = area.right - area.left, h = area.bottom - area.top;
    HPEN grid = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_3DLIGHT));
    HGDIOBJ old = SelectObject(dc, grid);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, figures);
    SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
    const auto label = [&](int x, int y, const std::wstring& t, UINT align) {
        RECT r{x - px(40), y, x + px(40), y + px(14)};
        if (align == DT_RIGHT)
            r = {x - px(80), y - px(7), x, y + px(7)};
        DrawTextW(dc, t.c_str(), -1, &r, align | DT_SINGLELINE | DT_NOPREFIX);
    };
    const auto signed_db = [](int db) {
        return db > 0   ? L"+" + std::to_wstring(db)
               : db < 0 ? L"−" + std::to_wstring(-db)
                        : std::wstring(L"0");
    };
    const auto x_of_hz = [&](double f) {
        return area.left + static_cast<int>(w * std::log10(f / 20) / 3);
    };
    const auto curve = [&](COLORREF colour, int width, int style, auto level_of) {
        HPEN pen = CreatePen(style, width, colour);
        SelectObject(dc, pen);
        for (int i = 0; i <= 160; ++i) {
            const double f = 20 * std::pow(10.0, 3.0 * i / 160);
            const POINT p = level_of(f, area.left + w * i / 160);
            if (i == 0)
                MoveToEx(dc, p.x, p.y, nullptr);
            else
                LineTo(dc, p.x, p.y);
        }
        SelectObject(dc, grid);
        DeleteObject(pen);
    };
    if (s.plot == e::Plot::empty) {
        SelectObject(dc, body);
        RECT r = area;
        DrawTextW(dc, wide(s.empty_text).c_str(), -1, &r,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else if (difference) {
        for (int db = 6; db >= -6; db -= 6) {
            const int y = area.top + static_cast<int>(h * (6.0 - db) / 12);
            MoveToEx(dc, area.left, y, nullptr);
            LineTo(dc, area.right, y);
            label(area.left - px(3), y, signed_db(db), DT_RIGHT);
        }
        const std::wstring pair =
            wide(first_word(s.playing.name)) + L" − " + wide(first_word(s.other.name));
        TextOutW(dc, area.left + px(4), area.top + 1, pair.c_str(), static_cast<int>(pair.size()));
        const std::size_t chosen = e::legend_index(s);
        curve(GetSysColor(COLOR_WINDOWTEXT), px(1.5), PS_SOLID, [&](double f, int x) {
            const double v = std::clamp(e::difference_db(s.change, chosen, f), -6.0, 6.0);
            return POINT{x, area.top + static_cast<int>(h * (6.0 - v) / 12)};
        });
    } else if (s.plot == e::Plot::decay) {
        for (int t = 0; t <= 4; ++t) {
            const int x = area.left + w * t / 4;
            MoveToEx(dc, x, area.top, nullptr);
            LineTo(dc, x, area.bottom);
            label(x, area.bottom + 1, std::to_wstring(t) + L" s", DT_CENTER);
        }
        for (int db = 0; db >= -60; db -= 10) {
            const int y = area.top + h * -db / 60;
            MoveToEx(dc, area.left, y, nullptr);
            LineTo(dc, area.right, y);
            label(area.left - px(3), y, signed_db(db), DT_RIGHT);
        }
        HPEN pen = CreatePen(PS_SOLID, px(1.5), GetSysColor(COLOR_HIGHLIGHT));
        SelectObject(dc, pen);
        MoveToEx(dc, area.left, area.top, nullptr);
        LineTo(dc, area.left + static_cast<int>(w * e::broadband_decay / 4), area.bottom);
        SelectObject(dc, grid);
        DeleteObject(pen);
    } else {
        const double lines[] = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
        const wchar_t* names[] = {L"20", L"50", L"100", L"200", L"500",
                                  L"1k", L"2k", L"5k",  L"10k", L"20k Hz"};
        for (int i = 0; i < 10; ++i) {
            const int x = x_of_hz(lines[i]);
            MoveToEx(dc, x, area.top, nullptr);
            LineTo(dc, x, area.bottom);
            label(x, area.bottom + 1, names[i], i == 9 ? DT_RIGHT : DT_CENTER);
        }
        for (int db = 6; db >= -30; db -= 6) {
            const int y = area.top + static_cast<int>(h * (6.0 - db) / 36);
            MoveToEx(dc, area.left, y, nullptr);
            LineTo(dc, area.right, y);
            label(area.left - px(3), y, signed_db(db), DT_RIGHT);
        }
        // The level axis's title, in the corner above its figures.
        TextOutW(dc, all.left, area.top, L"dB", 2);
        const std::size_t chosen = e::legend_index(s);
        const bool compared = s.question != nullptr;
        for (int pass = 0; pass < (compared ? 2 : 1); ++pass)
            for (std::size_t sp = 0; sp < s.legend; ++sp)
                curve(curve_colour(sp), pass ? 1 : (sp == chosen ? px(2) : 1),
                      pass ? PS_DASH : PS_SOLID, [&](double f, int x) {
                          double level = e::compared_db(s, sp, f);
                          if (pass == 0 && compared)
                              level += e::difference_db(s.change, sp, f);
                          level = std::max(-30.0, level);
                          return POINT{x, area.top + static_cast<int>(h * (6.0 - level) / 36)};
                      });
        if (s.cursor) {
            HPEN pen = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_WINDOWTEXT));
            SelectObject(dc, pen);
            const double at = s.cursor_hz > 0 ? s.cursor_hz : s.change.hz;
            MoveToEx(dc, x_of_hz(at), area.top, nullptr);
            LineTo(dc, x_of_hz(at), area.bottom);
            SelectObject(dc, grid);
            DeleteObject(pen);
        }
        if (compared) {
            // The pair's key in the top corner, with the slots' full names.
            const std::wstring key =
                L"—— " + wide(s.playing.name) + L"    ╌╌ " + wide(s.other.name);
            SelectObject(dc, small_font);
            SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
            const SIZE size = extent(small_font, key);
            TextOutW(dc, area.right - size.cx - px(6), area.top + px(3), key.c_str(),
                     static_cast<int>(key.size()));
        }
    }
    SelectObject(dc, old);
    DeleteObject(grid);
    FrameRect(dc, &area, GetSysColorBrush(COLOR_3DSHADOW));
}

// The playing side: a status in the window's text colour inside a
// highlight-coloured outline.
void draw_playing(const DRAWITEMSTRUCT& d, const Drawing& what) {
    const HDC dc = d.hDC;
    RECT r = d.rcItem;
    FillRect(dc, &r, GetSysColorBrush(COLOR_WINDOW));
    HPEN pen = CreatePen(PS_INSIDEFRAME, px(2), GetSysColor(COLOR_HIGHLIGHT));
    HGDIOBJ old_pen = SelectObject(dc, pen);
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, px(8), px(8));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
    SelectObject(dc, strong);
    RECT line{r.left + px(10), r.top + px(5), r.right - px(8), r.top + px(5) + line_height(strong)};
    DrawTextW(dc, what.first.c_str(), -1, &line, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, small_font);
    SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
    // The detail wraps whole rather than being cut.
    line.top = line.bottom + px(1);
    line.bottom = r.bottom - px(4);
    DrawTextW(dc, what.second.c_str(), -1, &line, DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

LRESULT CALLBACK window_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_DRAWITEM: {
        const auto* d = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
        const auto found = drawn.find(d->hwndItem);
        if (found == drawn.end())
            break;
        switch (found->second.kind) {
        case Drawn::plot:
            draw_plot(*d, false);
            break;
        case Drawn::difference:
            draw_plot(*d, true);
            break;
        case Drawn::playing:
            draw_playing(*d, found->second);
            break;
        case Drawn::bounded: {
            RECT r = d->rcItem;
            FillRect(d->hDC, &r, GetSysColorBrush(COLOR_WINDOW));
            SetBkMode(d->hDC, TRANSPARENT);
            SetTextColor(d->hDC, GetSysColor(COLOR_WINDOWTEXT));
            const HGDIOBJ old = SelectObject(d->hDC, found->second.font);
            DrawTextW(d->hDC, found->second.first.c_str(), -1, &r,
                      DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(d->hDC, old);
            break;
        }
        case Drawn::swatch: {
            RECT r = d->rcItem;
            FillRect(d->hDC, &r, GetSysColorBrush(COLOR_WINDOW));
            RECT line{r.left, (r.top + r.bottom) / 2 - px(1), r.right,
                      (r.top + r.bottom) / 2 + px(1)};
            HBRUSH brush = CreateSolidBrush(curve_colour(found->second.index));
            FillRect(d->hDC, &line, brush);
            DeleteObject(brush);
            break;
        }
        }
        return TRUE;
    }
    case WM_GETMINMAXINFO:
        // A mock-up that needs more than the runner's screen is still laid
        // out and drawn whole.
        reinterpret_cast<MINMAXINFO*>(lp)->ptMaxTrackSize = {4000, 4000};
        return 0;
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
    PrintWindow(window, dc, PW_CLIENTONLY | 2 /* PW_RENDERFULLCONTENT */);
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

// Every control's name and role as Microsoft Active Accessibility reads
// them, which screen readers use (UI Automation reads Win32 controls
// through the same proxy). A drop-down, typed value, slider, up-down or bar
// whose name is empty or only its value does not say what it sets.
struct Spoken {
    std::string role, name;
    bool nameless;
};
std::vector<Spoken> read_names(HWND window) {
    std::vector<Spoken> out;
    std::vector<HWND> children;
    EnumChildWindows(
        window,
        [](HWND child, LPARAM list) -> BOOL {
            reinterpret_cast<std::vector<HWND>*>(list)->push_back(child);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&children));
    for (HWND child : children) {
        if (unspoken.count(child))
            continue;
        wchar_t cls[64]{};
        GetClassNameW(child, cls, 64);
        const std::wstring kind(cls);
        const LONG style = GetWindowLongW(child, GWL_STYLE);
        if ((kind == L"Static" && (style & SS_TYPEMASK) != SS_OWNERDRAW) ||
            (kind == L"Button" && (style & BS_TYPEMASK) == BS_GROUPBOX) || kind == L"ComboLBox" ||
            (kind == L"Edit" && GetParent(child) != window))
            continue;
        IAccessible* object = nullptr;
        if (FAILED(AccessibleObjectFromWindow(child, static_cast<DWORD>(OBJID_CLIENT),
                                              accessible_iid, reinterpret_cast<void**>(&object))) ||
            !object)
            continue;
        VARIANT self;
        VariantInit(&self);
        self.vt = VT_I4;
        self.lVal = CHILDID_SELF;
        BSTR name = nullptr;
        std::wstring spoken;
        if (SUCCEEDED(object->get_accName(self, &name)) && name) {
            spoken = name;
            SysFreeString(name);
        }
        VARIANT role;
        VariantInit(&role);
        std::wstring role_name = kind;
        if (SUCCEEDED(object->get_accRole(self, &role)) && role.vt == VT_I4) {
            wchar_t words[64]{};
            GetRoleTextW(static_cast<DWORD>(role.lVal), words, 64);
            role_name = words;
        }
        object->Release();
        wchar_t value[256]{};
        GetWindowTextW(child, value, 256);
        const bool valued = kind == L"Edit" || kind == L"ComboBox";
        const bool nameless = spoken.empty() || (valued && spoken == value);
        out.push_back({narrow(role_name), narrow(spoken), nameless});
    }
    return out;
}

std::vector<std::wstring> list(std::initializer_list<const char*> words) {
    std::vector<std::wstring> out;
    for (const char* w : words)
        out.push_back(wide(w));
    return out;
}

struct Result {
    int needs = 0;   // In 1/96 inch.
    int region[3]{}; // Top, workspace, playback, in 1/96 inch.
    int curves = 0;
    std::string flex; // What `curves` measures.
    std::string too_wide;
    std::string cut; // Words cut short by design.
    std::string detail;
    std::vector<Spoken> names;
};

// One mock-up at the current scale: builds its window, lays it out at its
// target (or taller when it needs more), and measures it.
Result probe(const e::Scenario& s, const fs::path* picture) {
    grey.clear();
    unspoken.clear();
    drawn.clear();
    current = &s;
    const int column = px(e::analysis_column(s));
    const int left = px(e::margin), wide_px = column - 2 * left;
    RECT frame{0, 0, px(s.width), px(s.height)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_CLIPCHILDREN;
    AdjustWindowRectEx(&frame, style, FALSE, 0);
    HWND window = CreateWindowExW(0, L"OptionEProbe", wide(s.id).c_str(), style, 0, 0,
                                  frame.right - frame.left, frame.bottom - frame.top, nullptr,
                                  nullptr, GetModuleHandleW(nullptr), nullptr);
    Probe p(window, left, wide_px);
    const int gap = px(e::gap);
    const int form_label = px(72); // "Gain mode:", the widest form label.
    const auto& speakers = s.speaker_list;
    const bool bank = s.question != nullptr;

    // A problem in full (in Details): its icon, headline and fix on one
    // line, the detail under it, in a box.
    const auto problem = [&](const std::string& section, int region, const e::Problem& pr,
                             int before) {
        const std::size_t first = p.mark();
        Item fix;
        const bool beside = pr.fix && !pr.second;
        if (beside) {
            fix = p.button(pr.fix);
            fix.right = true;
        }
        const int text_w = wide_px - 2 * px(10) - px(16) - px(8) - (beside ? fix.w + px(8) : 0);
        std::vector<Item> line{p.icon(pr.tone), p.wrapped(pr.headline, strong, text_w)};
        if (beside)
            line.push_back(fix);
        p.row(section, region, "problem's headline", line, before, px(8), px(10));
        Item detail = p.wrapped(pr.detail, body, text_w);
        detail.at = px(24);
        p.row(section, region, "problem's detail", {detail}, px(2), px(8), px(10), false);
        if (pr.second) {
            Item a = p.button(pr.fix), b = p.button(wide(pr.second) + L" ▾");
            a.at = px(24);
            b.at = px(24) + a.w + px(8);
            p.row(section, region, "problem's buttons", {a, b}, px(6), px(8), px(10));
        }
        if (pr.details) {
            Item more = p.check(std::wstring(L"Show ") + wide(pr.details), false);
            more.at = px(24);
            p.row(section, region, "problem's details", {more}, px(4), px(8), px(10));
        }
        p.box(first);
    };
    // Lines that `words` needs at `w`.
    const auto lines_needed = [](const char* words, HFONT font, int w) {
        const int line = std::max(1, line_height(font));
        return (wrapped_height(font, wide(words), w) + line / 2) / line;
    };
    // The problems area (decision 19), bounded: with more than one problem,
    // or one too long for it, a summary line with the count and Review
    // All…; then the most serious problem, its headline at most two lines
    // and its detail at most three, with its fix always in view.
    const std::vector<const e::Problem*> problems = e::ordered_problems(s);
    std::string shortened;
    const auto problems_area = [&]() {
        if (problems.empty())
            return;
        const e::Problem& pr = *problems.front();
        const std::size_t first = p.mark();
        Item fix;
        const bool beside = pr.fix && !pr.second;
        if (beside) {
            fix = p.button(pr.fix);
            fix.right = true;
        }
        const int text_w = wide_px - 2 * px(10) - px(16) - px(8) - (beside ? fix.w + px(8) : 0);
        const bool long_headline = lines_needed(pr.headline, strong, text_w) > e::headline_lines;
        const bool long_detail = lines_needed(pr.detail, body, text_w) > e::detail_lines;
        const bool summary = problems.size() > 1 || long_headline || long_detail;
        if (summary) {
            const std::string count =
                problems.size() > 1
                    ? std::to_string(problems.size()) + " problems · the most serious first"
                    : std::string("1 problem · shortened here");
            Item review = p.button("Review All…");
            Probe::name(review.hwnd, problems.size() > 1
                                         ? L"Review All: every problem in full, in Details"
                                         : L"Review All: the problem in full, in Details");
            review.right = true;
            p.row("problems area", 0, "problems summary",
                  {p.icon(pr.tone), p.text(count.c_str(), strong), review}, gap + px(4), px(8),
                  px(10));
        }
        // Under a summary line the icon is the summary's; the problem's
        // words line up with the summary's.
        std::vector<Item> line;
        Item headline = p.bounded(pr.headline, strong, text_w, e::headline_lines);
        if (summary)
            headline.at = px(24);
        else
            line.push_back(p.icon(pr.tone));
        line.push_back(headline);
        if (beside)
            line.push_back(fix);
        p.row("problems area", 0, "problem's headline", line, summary ? px(6) : gap + px(4), px(8),
              px(10));
        Item detail = p.bounded(pr.detail, body, text_w, e::detail_lines);
        detail.at = px(24);
        p.row("problems area", 0, "problem's detail", {detail}, px(2), px(8), px(10), false);
        if (pr.second) {
            Item a = p.button(pr.fix), b = p.button(wide(pr.second) + L" ▾");
            a.at = px(24);
            b.at = px(24) + a.w + px(8);
            p.row("problems area", 0, "problem's buttons", {a, b}, px(6), px(8), px(10));
        }
        p.box(first);
        if (long_headline || long_detail)
            shortened = std::string("the problem's ") + (long_headline && long_detail
                                                             ? "headline and detail"
                                                         : long_headline ? "headline"
                                                                         : "detail");
    };

    // 1. Choose Filter, the name and the status.
    {
        Item choose = p.button("Choose Filter", BS_SPLITBUTTON);
        Item status = p.text(s.status, body);
        status.right = true;
        // Bypass beside the status: both say whether the filter is processing.
        Item bypass = p.check("Bypass", false);
        const int name_most = wide_px - choose.w - status.w - bypass.w - px(32);
        Item name = p.clipped(wide(s.filter_name), strong, name_most);
        p.row("Choose Filter, name, status", 0, "Choose Filter, name, status, Bypass",
              {choose, name, status, bypass}, 0, px(8));
    }
    // 2. The problems area.
    problems_area();
    // 3. The comparison, or one filter's sentence; the quiet line when there
    // is no problem.
    if (bank) {
        Item match = p.check("Match levels", s.matched);
        match.right = true;
        p.row("comparison", 0, "comparison heading",
              {p.text(s.question, strong), match, p.button("Start Blind Test")}, gap + px(4),
              px(10));
        // Two equal sides, then (in a bank) a menu at its own width that
        // changes the compared slot without playing it (the layout policy:
        // a menu takes its own width).
        const std::wstring change_title = L"Compare with… ▾";
        const int change_w =
            std::max(static_cast<int>(extent(body, change_title).cx) + px(24), px(75));
        const int half = (wide_px - px(8)) / 2;
        const int side = s.change_menu ? (wide_px - 2 * px(8) - change_w) / 2 : half;
        // Each side's detail wraps whole onto another line where it must,
        // so a long name keeps its folder and its figures.
        const std::wstring playing_title = L"✓ Playing " + wide(s.playing.name);
        const std::wstring play_title = L"Play " + wide(s.other.name);
        const int side_h = std::max(
            line_height(strong) +
                wrapped_height(small_font, wide(s.playing.detail), side - px(18)) + px(12),
            wrapped_height(body, play_title + L"\n" + wide(s.other.detail), side - px(16)) +
                px(10));
        Item playing =
            p.owner_drawn({Drawn::playing, 0, playing_title, wide(s.playing.detail)}, side, side_h,
                          L"Playing " + wide(s.playing.name) + L", " + wide(s.playing.detail));
        HWND play = p.make(L"BUTTON", play_title + L"\n" + wide(s.other.detail),
                           WS_TABSTOP | BS_MULTILINE | BS_LEFT | BS_PUSHBUTTON, body);
        Probe::name(play, L"Play " + wide(s.other.name) + L", " + wide(s.other.detail));
        // Each slot keeps its side when the other plays.
        std::vector<Item> pair{playing, Item{play, side, side_h}};
        if (s.playing_right)
            std::swap(pair[0], pair[1]);
        if (s.change_menu) {
            Item change = p.button(change_title);
            Probe::name(change.hwnd, L"Compare with: choose another filter to compare with the "
                                     L"one playing; does not play it");
            pair.push_back(change);
        }
        p.row("comparison", 0, "the pair", pair, px(6), px(8));
        if (s.keep) {
            Item keep_now = p.button("Keep Now"), keep_before = p.button("Keep Before");
            keep_before.at = side + px(8);
            p.row("comparison", 0, "Keep Now, Keep Before", {keep_now, keep_before}, px(6), px(8));
            p.row("comparison", 0, "Auto-Reload's line",
                  {p.wrapped(s.keep_note, small_font, wide_px, true)}, px(4));
        }
    } else if (s.description) {
        p.row("description", 0, "description", {p.wrapped(s.description, body, wide_px)},
              gap + px(4));
    }
    if (s.quiet && problems.empty())
        p.row("quiet line", 0, "quiet line", {p.wrapped(s.quiet, small_font, wide_px, true)}, gap);
    // 4. The workspace bar: push-like radio buttons side by side, centred.
    const bool beside = e::alongside(s);
    {
        std::vector<Item> bar;
        int total = 0;
        const e::Workspace shown =
            beside && s.workspace == e::Workspace::speakers ? e::Workspace::analysis : s.workspace;
        const std::pair<const char*, e::Workspace> all[] = {{"Response", e::Workspace::analysis},
                                                            {"Speakers", e::Workspace::speakers},
                                                            {"Details", e::Workspace::details}};
        for (const auto& [label, which] : all) {
            if (beside && which == e::Workspace::speakers)
                continue;
            Item b = p.push_like(label, which == shown);
            if (bar.empty())
                SetWindowLongW(b.hwnd, GWL_STYLE, GetWindowLongW(b.hwnd, GWL_STYLE) | WS_GROUP);
            b.w = std::max(b.w, px(90));
            total += b.w;
            bar.push_back(b);
        }
        // "Show:" says the bar chooses what the lower part shows.
        Item show = p.text("Show:", body, true);
        bar.insert(bar.begin(), show);
        total += show.w + px(6);
        // At the bar's end, where both columns fit: the user's choice of
        // Speakers beside Response (decision 21). The bar is centred where
        // there is room, and moves towards the start where the choice
        // needs it.
        const bool offered = e::beside_offered(s);
        Item choice{};
        if (offered)
            choice = p.check(L"Speakers beside Response", beside);
        int x = (wide_px - total) / 2;
        if (offered)
            x = std::max(0, std::min(x, wide_px - choice.w - px(8) - total));
        for (Item& b : bar) {
            b.at = x;
            x += b.w + (b.hwnd == show.hwnd ? px(6) : 0);
        }
        if (offered) {
            SetWindowLongW(choice.hwnd, GWL_STYLE,
                           GetWindowLongW(choice.hwnd, GWL_STYLE) | WS_GROUP);
            Probe::name(choice.hwnd, L"Show Speakers beside Response");
            choice.at = wide_px - choice.w;
            bar.push_back(choice);
        }
        p.row("workspace bar", 0, "workspace bar", bar, gap + px(2), 0);
    }
    // Adjust's controls, in a box, in Speakers.
    const auto adjust = [&](Probe& q, const e::Speaker& sp, int inner_w, int region) {
        const std::size_t first = q.mark();
        const std::wstring who = wide(sp.name) + L" · " + wide(sp.output);
        q.row("Adjust", region, "Adjust's heading",
              {q.clipped(L"Adjusting " + who, strong, inner_w - px(20))}, px(8), px(6), px(10));
        // The edit's scope before the edit (the walkthrough of 19 December).
        if (bank)
            q.row("Adjust", region, "Adjust's scope",
                  {q.wrapped("These settings apply to every filter in the bank.", body,
                             inner_w - px(20), true)},
                  px(2), px(6), px(10), false);
        std::vector<Item> one{q.text("Trim:", body, true)};
        for (const Item& i : q.number(sp.trim, px(44), who + L", trim, dB"))
            one.push_back(i);
        one.push_back(q.text("dB", body));
        std::vector<Item> delay{q.text("Delay:", body, true)};
        for (const Item& i : q.number(sp.delay_samples, px(44), who + L", delay"))
            delay.push_back(i);
        Item unit = q.combo("samples", list({"samples", "ms"}));
        Probe::name(unit.hwnd, who + L", delay unit");
        delay.push_back(unit);
        const auto across = [&](const std::vector<Item>& items) {
            int w = 0;
            for (const Item& i : items)
                w += i.w + px(6);
            return w;
        };
        // Trim and Delay share a line where they fit; otherwise Delay has
        // its own, as on macOS.
        const bool shared = across(one) + across(delay) <= inner_w - 2 * px(10);
        if (shared)
            one.insert(one.end(), delay.begin(), delay.end());
        std::vector<Item>& with_delay = shared ? one : delay;
        // The equivalent beside the delay where there is room, otherwise
        // in the note under it.
        Item equivalent = q.text(L"= " + wide(sp.delay_ms) + L" ms", body, true);
        const bool room = across(with_delay) + equivalent.w <= inner_w - 2 * px(10);
        if (room)
            with_delay.push_back(equivalent);
        else
            ShowWindow(equivalent.hwnd, SW_HIDE);
        q.row("Adjust", region, "Adjust, first line", one, px(6), px(6), px(10));
        if (!shared)
            q.row("Adjust", region, "Adjust, delay line", delay, px(6), px(6), px(10));
        Item reset = q.button(L"Reset Alignment…");
        Probe::name(reset.hwnd, L"Reset alignment of " + who + L": trim, delay and polarity");
        reset.right = true;
        q.row("Adjust", region, "Adjust, second line",
              {q.text("Polarity:", body, true), q.combo(sp.polarity, list({"Normal", "Inverted"})),
               reset},
              px(6), px(6), px(10));
        const int below = static_cast<int>(sp.peak_below);
        std::string note =
            room ? std::string()
                 : std::string("Delay ") + sp.delay_samples + " samples = " + sp.delay_ms + " ms. ";
        note += "Peak so far " + std::to_string(below) + " dB below clipping (−" +
                std::to_string(below) + ".0 dBFS).";
        q.row("Adjust", region, "Adjust's note",
              {q.wrapped(note.c_str(), small_font, inner_w - px(20), true)}, px(6), px(6), px(10),
              false);
        q.box(first);
    };
    // The Speakers workspace: Reset All, the table of every speaker (a
    // panel that scrolls within its place past three rows) and Adjust.
    struct Panel {
        HWND hwnd;
        int content;
    };
    std::vector<Panel> panels;
    const auto speakers_workspace = [&](Probe& q, int w, int region) {
        Item reset = q.button("Reset All Peaks");
        reset.right = true;
        q.row("Speakers", region, "Speakers heading",
              {q.text("Speakers", strong), reset,
               Probe::named(q.button(L"Reset All Alignment…"),
                            L"Reset alignment of every speaker: trim, delay and polarity")},
              region == 3 ? 0 : gap, px(8));
        HWND panel =
            q.make(L"OptionEProbe", L"", WS_VSCROLL | WS_CLIPCHILDREN, body, WS_EX_CLIENTEDGE);
        Probe::name(panel, L"Speakers");
        SetWindowPos(panel, nullptr, 0, 0, w, px(200), SWP_NOZORDER | SWP_NOMOVE);
        SCROLLINFO bar{sizeof bar, SIF_RANGE | SIF_PAGE | SIF_DISABLENOSCROLL, 0, 100, 10, 0, 0};
        SetScrollInfo(panel, SB_VERT, &bar, TRUE);
        RECT inside;
        GetClientRect(panel, &inside);
        const int row_w = inside.right - px(12);
        Probe t(panel, px(6), row_w);
        for (std::size_t i = 0; i < speakers.size(); ++i) {
            const e::Speaker& sp = speakers[i];
            const std::wstring who = wide(sp.name) + L" · " + wide(sp.output);
            const std::size_t first = t.mark();
            const int inner = i == s.selected ? px(10) : 0;
            Item mute = t.check("Mute", false);
            mute.right = true;
            Item solo = t.check("Solo", false);
            Probe::name(mute.hwnd, who + L", mute");
            Probe::name(solo.hwnd, who + L", solo");
            t.row(
                "speaker table", 1, "speaker's name, Mute and Solo",
                {t.clipped(who, strong, row_w - 2 * inner - mute.w - solo.w - px(20)), mute, solo},
                i == 0 ? 0 : px(i == s.selected || i == s.selected + 1 ? 14 : 8), px(8), inner);
            wchar_t level[96];
            std::swprintf(level, 96, L"−%.1f dBFS · peak so far %.0f dB below clipping",
                          -sp.now_dbfs, sp.peak_below);
            t.row("speaker table", 1, "speaker's level",
                  {t.bar(sp.now_dbfs, who + L", level now"), t.text(level, small_font)}, px(3),
                  px(6), inner);
            const std::string adjusted = sp.adjusted()
                                             ? std::string("Trim ") + sp.trim + " dB · delay " +
                                                   sp.delay_samples + " samples · " + sp.polarity
                                             : std::string("No adjustments");
            t.row("speaker table", 1, "speaker's adjustments",
                  {t.text(adjusted.c_str(), small_font, true)}, px(2), px(6), inner, false);
            if (i == s.selected)
                t.box(first);
        }
        const int content = t.lay_out(px(8), 0);
        for (const auto& wdt : t.widths_)
            q.fixed_.push_back(wdt);
        // Three rows, the least the table gives up to.
        const int each = (content - px(8) - px(e::margin_vertical)) /
                         std::max<int>(1, static_cast<int>(speakers.size()));
        const int least =
            std::min<int>(static_cast<int>(speakers.size()), e::table_least_rows) * each + px(16);
        panels.push_back({panel, content});
        q.flex_row("Speakers", region, "speaker table", Item{panel, w, least}, least, px(6));
        adjust(q, speakers[s.selected], w, region);
    };
    // The Details workspace: every problem in full, Filter and signal,
    // Processing time, then the technical details with Copy Diagnostics and
    // Show Log.
    const auto details_workspace = [&]() {
        if (!problems.empty()) {
            p.row("problems in full", 1, "Problems heading",
                  {p.text(problems.size() > 1 ? "Problems, the most serious first" : "Problem",
                          strong)},
                  gap);
            for (const e::Problem* pr : problems)
                problem("problems in full", 1, *pr, px(10));
        }
        const auto facts = [&](const char* section, const auto& rows) {
            p.row(section, 1, (std::string(section) + " heading").c_str(),
                  {p.text(section, strong)}, gap + px(4));
            for (const auto& [fact, value] : rows) {
                Item words = p.wrapped(value, body, wide_px - px(148));
                words.at = px(148);
                p.row(section, 1, fact,
                      {p.label((std::string(fact) + ":").c_str(), px(140)), words}, px(4), px(8), 0,
                      false);
            }
        };
        facts("Filter and signal", e::filter_facts);
        facts("Processing time", e::processing_facts);
        p.row("Processing time", 1, "About these figures",
              {p.wrapped(e::processing_about, small_font, wide_px, true)}, px(6));
        Item copy = p.button("Copy Diagnostics");
        copy.right = true;
        p.row("Technical details", 1, "Technical details heading",
              {p.text("Technical details", strong), copy, p.button("Show Log")}, gap + px(4),
              px(8));
        std::wstring text = wide(e::technical_text);
        for (std::size_t at = text.find(L'\n'); at != std::wstring::npos;
             at = text.find(L'\n', at + 2))
            text.replace(at, 1, L"\r\n");
        HWND box = p.make(L"EDIT", text, WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
                          small_font, WS_EX_CLIENTEDGE);
        Probe::name(box, L"Technical details");
        const int least = e::details_least_lines * line_height(small_font) + px(8);
        p.flex_row("Technical details", 1, "technical details", Item{box, wide_px, least}, least,
                   px(6));
    };
    // 5. The workspace.
    if (s.workspace == e::Workspace::details) {
        details_workspace();
    } else if (s.workspace == e::Workspace::speakers && !beside) {
        speakers_workspace(p, wide_px, 1);
    } else {
        // Response: view, input, legend, plot, difference strip, cursor,
        // caption with Plot options, finding and the selected speaker.
        if (s.plot != e::Plot::empty) {
            std::vector<Item> views;
            bool first = true;
            for (const char* v : {"Impulse", "Frequency", "Phase", "Decay", "Routing"}) {
                Item b = p.push_like(
                    v, (std::string(v) == "Decay") == (s.plot == e::Plot::decay) &&
                           (std::string(v) == "Decay" || std::string(v) == "Frequency"));
                if (first)
                    SetWindowLongW(b.hwnd, GWL_STYLE, GetWindowLongW(b.hwnd, GWL_STYLE) | WS_GROUP);
                first = false;
                views.push_back(b);
            }
            Item input = p.text("Input:", body, true);
            input.right = true;
            views.push_back(input);
            views.push_back(p.combo(s.selected % 2 ? "2 (Right)" : s.input,
                                    list({"1 (Left)", "2 (Right)", "Both"})));
            p.row("plot", 1, "views and input", views, gap, 0);
        }
        if (s.legend > 0) {
            std::vector<Item> legend;
            const std::size_t chosen = e::legend_index(s);
            const int each = (wide_px - px(12) * 2) / static_cast<int>(s.legend);
            for (std::size_t i = 0; i < s.legend; ++i) {
                const e::Speaker& sp = speakers[e::legend_speaker(s, i)];
                legend.push_back(p.owner_drawn({Drawn::swatch, i, {}, {}}, px(16), px(10), L""));
                unspoken.insert(legend.back().hwnd);
                Item radio = p.check(sp.name, i == chosen, BS_AUTORADIOBUTTON);
                if (i == 0)
                    SetWindowLongW(radio.hwnd, GWL_STYLE,
                                   GetWindowLongW(radio.hwnd, GWL_STYLE) | WS_GROUP);
                radio.w = std::min(radio.w, each - px(20));
                // Win32 buttons cut without an ellipsis: the name is cut
                // short in the middle to fit, and read whole.
                const std::wstring whole = wide(sp.name);
                const std::wstring shown = fit_middle(body, whole, radio.w - px(24));
                if (shown != whole) {
                    SetWindowTextW(radio.hwnd, shown.c_str());
                    Probe::name(radio.hwnd, whole);
                    p.cut_short("legend entry", static_cast<int>(extent(body, whole).cx) + px(24),
                                radio.w);
                }
                legend.push_back(radio);
            }
            p.row("plot", 1, "legend (selects the speaker)", legend, px(6), px(4));
        }
        {
            const std::wstring spoken = s.plot == e::Plot::decay   ? L"Decay, both inputs"
                                        : s.plot == e::Plot::empty ? L"Plot, empty"
                                                                   : L"Frequency response, input "
                                                                     L"1, dB relative to the input";
            p.flex_row("plot", 1, "plot",
                       p.owner_drawn({Drawn::plot, 0, {}, {}}, wide_px, p.plot_least(), spoken),
                       p.plot_least(), px(e::gap));
        }
        if (bank && s.plot == e::Plot::frequency)
            p.row("plot", 1, "difference strip",
                  {p.owner_drawn({Drawn::difference, 0, {}, {}}, wide_px, px(e::difference_height),
                                 L"Difference between the pair, dB")},
                  px(4), 0, 0, false);
        if (s.cursor)
            p.row("plot", 1, "cursor readout", {p.wrapped(s.cursor_line, body, wide_px)}, px(6));
        if (s.plot == e::Plot::frequency) {
            Item options = p.check("Show plot options", s.plot_options_open);
            options.right = true;
            p.row("plot", 1, "caption",
                  {p.text("Plot shows:", small_font, true),
                   Probe::named(p.combo(s.plot_shows, list({"Effective response", "Filter only"})),
                                L"Plot shows"),
                   options},
                  px(4), px(8));
            if (s.plot_options_open) {
                // Contextual to the plot: smoothing, the cursor, the
                // difference strip, the paths and Copy Data.
                Item copy = p.button("Copy Data");
                copy.right = true;
                p.row(
                    "Plot options", 1, "Plot options",
                    {p.text("Smoothing:", small_font, true),
                     Probe::named(p.combo("1/6 octave", list({"None", "1/24 octave", "1/12 octave",
                                                              "1/6 octave", "1/3 octave"})),
                                  L"Smoothing"),
                     copy},
                    px(6), px(8), px(16));
                p.row("Plot options", 1, "Plot options",
                      {p.check("Show cursor", s.cursor), p.check("Show difference", bank),
                       p.check("Show paths", false)},
                      px(6), px(12), px(16));
            }
        } else if (s.plot == e::Plot::decay) {
            Item times = p.check("Show decay times by band", false);
            times.right = true;
            p.row("plot", 1, "caption", {p.check("Show bands", false), times}, px(4), px(8));
        }
        if (s.finding.headline) {
            const e::Finding& f = s.finding;
            p.row("finding", 1, "finding's headline", {p.wrapped(f.headline, strong, wide_px)},
                  gap);
            p.row("finding", 1, "Try", {p.wrapped(f.try_this, body, wide_px)}, px(2));
            p.row("finding", 1, "more", {p.check(wide(f.more), s.finding_open)}, px(2));
            if (s.finding_open) {
                p.row("finding", 1, "Might mean", {p.wrapped(f.might_mean, body, wide_px, true)},
                      px(2));
                p.row("finding", 1, "the rest", {p.wrapped(f.rest, body, wide_px, true)}, px(2));
            }
        }
        // The selected speaker, in one row; where Speakers shows beside,
        // its table has the selection.
        if (s.strip && !beside) {
            const e::Speaker& sp = speakers[s.selected];
            const std::wstring who = wide(sp.name) + L" · " + wide(sp.output);
            std::vector<std::wstring> all;
            for (const e::Speaker& other : speakers)
                all.push_back(wide(other.name) + L" · " + wide(other.output));
            wchar_t level[32];
            std::swprintf(level, 32, L"−%.1f dBFS", -sp.now_dbfs);
            Item bar = p.bar(sp.now_dbfs, who + L", level now");
            Item now = p.text(level, body);
            Item mute = p.check("Mute", false);
            mute.right = true;
            Item solo = p.check("Solo", false);
            Probe::name(mute.hwnd, who + L", mute");
            Probe::name(solo.hwnd, who + L", solo");
            Item open = p.button(sp.adjusted() ? "Adjusted…" : "Adjust…");
            Probe::name(open.hwnd, sp.adjusted() ? L"Adjust " + wide(sp.name) +
                                                       L" in Speakers; adjusted: "
                                                       L"trim " +
                                                       wide(sp.trim) + L" dB, delay " +
                                                       wide(sp.delay_samples) + L" samples, " +
                                                       wide(sp.polarity)
                                                 : L"Adjust " + wide(sp.name) + L" in Speakers");
            // The speaker's menu takes what the rest of the row leaves, as
            // the macOS one yields, and shows the start of a long name.
            const int rest = bar.w + now.w + mute.w + solo.w + open.w + 5 * px(8);
            Item speaker = p.combo(who, all, std::min(px(220), wide_px - rest));
            Probe::name(speaker.hwnd, L"Speaker");
            p.row("selected speaker", 1, "selected speaker", {speaker, bar, now, mute, solo, open},
                  gap, px(8));
        }
    }
    // 6. Playback, with today's controls, always at the bottom.
    {
        const int slider_w = std::clamp(wide_px - px(380), px(110), px(280));
        const int unit_w = px(40);
        Item mode_label = p.label("Gain mode:", form_label);
        p.row("playback", 2, "Gain and Gain mode",
              {p.label("Gain:", px(36)), p.slider(60, slider_w, L"Gain"),
               Probe::named(p.edit(wide(s.gain), px(56)), L"Gain, dB"),
               Item{p.text("dB", body, true).hwnd, unit_w, px(15)}, mode_label,
               Probe::named(
                   p.combo(s.gain_mode, list({"Manual", "Auto (Estimated)", "Clip-safe (Static)"})),
                   L"Gain mode")},
              gap + px(6), px(6));
        wchar_t mix[8];
        std::swprintf(mix, 8, L"%d", s.mix);
        p.row("playback", 2, "Mix and Latency",
              {p.label("Mix:", px(36)), p.slider(s.mix, slider_w, L"Mix", !s.mix_fixed),
               Probe::named(p.edit(mix, px(56)), L"Mix, % wet"),
               Item{p.text("% wet", body, true).hwnd, unit_w, px(15)},
               p.label("Latency:", form_label),
               Probe::named(p.combo(s.latency, list({"0 frames", "64 frames", "128 frames",
                                                     "256 frames", "512 frames", "1024 frames",
                                                     "2048 frames", "4096 frames"})),
                            L"Latency")},
              px(6), px(6));
        // Mix's ends, as today's window labels them.
        Item dry = p.text("Dry", figures, true), wet = p.text("Wet", figures, true);
        dry.at = px(42);
        wet.at = px(42) + slider_w - wet.w;
        p.row("playback", 2, "Mix's ends", {dry, wet}, 0, 0, 0, false);
        if (s.mix_note)
            p.row("playback", 2, "Mix's note", {p.wrapped(s.mix_note, small_font, wide_px, true)},
                  px(4));
    }

    const int top = px(e::margin_vertical);
    int least = p.lay_out(top, px(s.height));
    // Speakers beside Response, where the user chose it (decision 21).
    int right_least = 0;
    std::optional<Probe> right;
    if (beside) {
        const int x = column + px(16), w = px(s.width) - column - px(32);
        right.emplace(window, x, w);
        speakers_workspace(*right, w, 3);
        right_least = right->lay_out(top, px(s.height));
        for (const auto& wdt : right->widths_) {
            p.fixed_.push_back(wdt);
            p.widths_.push_back(wdt);
        }
    }
    least = std::max(least, right_least);
    const int height = std::max(px(s.height), least);
    if (height != px(s.height)) {
        p.lay_out(top, height);
        if (right)
            right->lay_out(top, height);
        RECT grow{0, 0, px(s.width), height};
        AdjustWindowRectEx(&grow, style, FALSE, 0);
        SetWindowPos(window, nullptr, 0, 0, grow.right - grow.left, grow.bottom - grow.top,
                     SWP_NOZORDER | SWP_NOMOVE);
    }
    // Each table's scroll bar, for the rows its place shows.
    for (const Panel& panel : panels) {
        RECT shown;
        GetClientRect(panel.hwnd, &shown);
        SCROLLINFO bar{sizeof bar,
                       SIF_RANGE | SIF_PAGE | SIF_DISABLENOSCROLL,
                       0,
                       panel.content,
                       static_cast<UINT>(shown.bottom),
                       0,
                       0};
        SetScrollInfo(panel.hwnd, SB_VERT, &bar, TRUE);
    }
    ShowWindow(window, SW_SHOWNOACTIVATE);
    UpdateWindow(window);
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (picture)
        keep_picture(window, *picture);

    Result out;
    const auto units = [](int pixels) { return static_cast<int>(std::lround(pixels / scale)); };
    out.needs = units(least);
    for (int i = 0; i < 3; ++i)
        out.region[i] = units(p.region_[i]);
    const bool plotted =
        s.workspace == e::Workspace::analysis || (s.workspace == e::Workspace::speakers && beside);
    out.flex = plotted                                ? "plot"
               : s.workspace == e::Workspace::details ? "technical details"
                                                      : "table";
    out.curves = units(p.flex_height()) - (plotted ? e::axis_bottom : 0);
    std::ostringstream detail;
    detail << "\n| Section | Height |\n| --- | --- |\n";
    for (const auto& [section, h] : p.sections_)
        detail << "| " << section << " | " << units(h) << " |\n";
    detail << "\n| Row | Natural width | Width it has |\n| --- | --- | --- |\n";
    for (const auto& wdt : p.widths_) {
        detail << "| " << wdt.name << " | " << units(wdt.natural) << " | " << units(wdt.available)
               << " |\n";
        if (wdt.natural > wdt.available)
            out.too_wide += (out.too_wide.empty() ? "" : ", ") + wdt.name + " (" +
                            std::to_string(units(wdt.natural)) + ")";
    }
    for (const auto& wdt : p.cut_) {
        detail << "| " << wdt.name << " (cut short in the middle if too long) | "
               << units(wdt.natural) << " | " << units(wdt.available) << " |\n";
        if (wdt.natural > wdt.available)
            out.cut += (out.cut.empty() ? "" : ", ") + wdt.name + " (" +
                       std::to_string(units(wdt.natural)) + ")";
    }
    // Every word the window shows, checked where it is drawn rather than
    // from the rows listed: a control past the window's edge, or words cut
    // off without an ellipsis, fail; words cut short with an ellipsis are
    // reported, so that none is cut unseen.
    struct Walk {
        HWND window;
        RECT client;
        std::string fails, cut;
    } walk{window, {}, {}, {}};
    GetClientRect(window, &walk.client);
    EnumChildWindows(
        window,
        [](HWND h, LPARAM param) -> BOOL {
            Walk& w = *reinterpret_cast<Walk*>(param);
            if (!IsWindowVisible(h))
                return TRUE;
            RECT r;
            GetWindowRect(h, &r);
            MapWindowPoints(nullptr, w.window, reinterpret_cast<POINT*>(&r), 2);
            wchar_t kind[32] = {};
            GetClassNameW(h, kind, 32);
            wchar_t words[512] = {};
            GetWindowTextW(h, words, 512);
            const std::wstring text(words);
            const std::wstring first = text.substr(0, text.find(L'\n'));
            const std::string shown =
                narrow(first.substr(0, 35)) + (first.size() > 35 || first != text ? "…" : "");
            const auto add = [](std::string& to, const std::string& what) {
                if (to.find(what) == std::string::npos)
                    to += (to.empty() ? "" : ", ") + what;
            };
            if ((r.right > w.client.right + 1 || r.left < w.client.left - 1) && r.right > r.left) {
                add(w.fails, "past the window's edge: " + (text.empty() ? narrow(kind) : shown));
                return TRUE;
            }
            if (text.empty())
                return TRUE;
            const auto font = reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0));
            const int wide_px = r.right - r.left, high = r.bottom - r.top;
            const int need = static_cast<int>(extent(font, text).cx);
            const LONG style = GetWindowLongW(h, GWL_STYLE);
            const std::wstring cls(kind);
            if (cls == L"Button") {
                const LONG type = style & BS_TYPEMASK;
                if (type == BS_OWNERDRAW || type == BS_GROUPBOX)
                    return TRUE;
                const bool glyph =
                    type != BS_PUSHBUTTON && type != BS_DEFPUSHBUTTON && !(style & BS_PUSHLIKE);
                if (style & BS_MULTILINE) {
                    if (wrapped_height(font, text, wide_px - px(16)) + px(6) > high + 1)
                        add(w.fails, "cut off: " + shown);
                } else if (need + (glyph ? px(20) : px(8)) > wide_px + 1) {
                    add(w.fails, "cut off: " + shown);
                }
            } else if (cls == L"Static") {
                const LONG type = style & SS_TYPEMASK;
                if (type == SS_OWNERDRAW || type == SS_ICON || type == SS_BITMAP)
                    return TRUE;
                if ((style & SS_ELLIPSISMASK) && (style & SS_EDITCONTROL)) {
                    // Bounded to some lines, the last ending in an ellipsis.
                    const int line = std::max(1, line_height(font));
                    if (wrapped_height(font, text, wide_px) > high + line / 2)
                        add(w.cut, shown);
                } else if (style & SS_ELLIPSISMASK) {
                    if (need > wide_px + 1)
                        add(w.cut, shown);
                } else if (type == SS_LEFTNOWORDWRAP || type == SS_SIMPLE) {
                    if (need > wide_px + 1)
                        add(w.fails, "cut off: " + shown);
                } else {
                    // Lines needed against lines shown: heights differ by
                    // rounding between scales.
                    const int line = std::max(1, line_height(font));
                    const int lines = wrapped_height(font, text, wide_px) / line;
                    if (lines > std::max(1, (high + line / 2) / line))
                        add(w.fails, "cut off: " + shown);
                }
            } else if (cls == L"ComboBox") {
                if (need + px(30) > wide_px + 1)
                    add(w.fails, "cut off: " + shown);
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&walk));
    if (!walk.fails.empty())
        out.too_wide += (out.too_wide.empty() ? "" : ", ") + walk.fails;
    if (!walk.cut.empty())
        out.cut += (out.cut.empty() ? "" : ", ") + walk.cut;
    if (!shortened.empty())
        out.cut += (out.cut.empty() ? "" : ", ") + shortened + " (bounded)";
    out.detail = detail.str();
    out.names = read_names(window);
    DestroyWindow(window);
    return out;
}

void make_fonts(const LOGFONTW& base) {
    for (HFONT f : {body, small_font, strong, figures})
        if (f)
            DeleteObject(f);
    LOGFONTW font = base;
    font.lfHeight = static_cast<LONG>(std::lround(base.lfHeight * scale));
    body = CreateFontIndirectW(&font);
    font.lfHeight = static_cast<LONG>(std::lround(base.lfHeight * scale * 11.0 / 12));
    small_font = CreateFontIndirectW(&font);
    font.lfHeight = static_cast<LONG>(std::lround(base.lfHeight * scale * 10.0 / 12));
    figures = CreateFontIndirectW(&font);
    font = base;
    font.lfHeight = static_cast<LONG>(std::lround(base.lfHeight * scale));
    font.lfWeight = FW_SEMIBOLD;
    strong = CreateFontIndirectW(&font);
}

} // namespace

int main(int argc, char** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX controls{sizeof controls, ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES |
                                                       ICC_UPDOWN_CLASS | ICC_PROGRESS_CLASS |
                                                       ICC_BAR_CLASSES};
    InitCommonControlsEx(&controls);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    CoCreateInstance(prop_services_clsid, nullptr, CLSCTX_INPROC_SERVER, prop_services_iid,
                     reinterpret_cast<void**>(&annotations));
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
    // The system's message font at 96 DPI, as the Windows window makes it,
    // scaled for each display scaling below.
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    LOGFONTW base{};
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, 96))
        base = metrics.lfMessageFont;
    else {
        base.lfHeight = -12;
        wcscpy_s(base.lfFaceName, LF_FACESIZE, L"Segoe UI");
    }
    measure = CreateCompatibleDC(nullptr);

    std::ostringstream report, details, spoken;
    report << "# Option E with Windows' standard controls (PLUG-101, step 0)\n\n"
           << "Message font " << narrow(base.lfFaceName) << ", " << -base.lfHeight
           << " px at 96 DPI (system DPI " << GetDpiForSystem() << "); margins " << e::margin
           << " at the sides and " << e::margin_vertical << " above and below, gaps " << e::gap
           << "; the plot's curves at least " << e::plot_least << ". Sizes in 1/96 inch. "
           << "Display scaling is simulated: the fonts and the window's own sizes are made at "
              "each scale on this machine's 96 DPI screen, so the system's check-box and "
              "radio glyphs stay at their 96 DPI size.\n\n"
           << "| Mock-up | Size | Needs at 100% | 125% | 150% | 200% | Top | Workspace | "
              "Playback | Flexible part at the size | Rows too wide |\n| --- | --- | --- | --- | "
              "--- | --- | --- | --- | --- | --- | --- |\n";
    spoken << "\n# Accessible names on Windows (PLUG-101, step 0)\n\nAs Microsoft Active "
              "Accessibility reads each control at 100%: its role and name. ! marks a control "
              "whose name is empty or only its value.\n";
    int failures = 0;
    const double scales[] = {1.0, 1.25, 1.5, 2.0};
    std::map<std::string, std::vector<Result>> results;
    for (const double sc : scales) {
        scale = sc;
        make_fonts(base);
        for (const e::Scenario& s : e::scenarios) {
            const std::string at =
                sc == 1.0 ? "" : "-" + std::to_string(static_cast<int>(sc * 100));
            const std::string id = s.id;
            const bool keep =
                sc == 1.0 ||
                (sc == 1.5 && (id == "E-560-room-correction" || id == "E-560-exceptions" ||
                               id == "E-960-analysis" || id == "E-560-speakers" ||
                               id == "E-560-details" || id == "E-560-long-problem"));
            const fs::path picture = folder / (std::string(s.id) + at + "-windows.bmp");
            results[s.id].push_back(probe(s, keep ? &picture : nullptr));
        }
    }
    for (const e::Scenario& s : e::scenarios) {
        const std::vector<Result>& r = results[s.id];
        const Result& first = r.front();
        std::string too_wide;
        bool fits = true;
        for (std::size_t i = 0; i < r.size(); ++i) {
            fits = fits && r[i].needs <= s.height && r[i].too_wide.empty();
            if (!r[i].too_wide.empty() && too_wide.find(r[i].too_wide) == std::string::npos)
                too_wide += (too_wide.empty() ? "" : "; ") +
                            std::to_string(static_cast<int>(scales[i] * 100)) +
                            "%: " + r[i].too_wide;
            if (!r[i].cut.empty() && too_wide.find(r[i].cut) == std::string::npos)
                too_wide += (too_wide.empty() ? "" : "; ") +
                            std::to_string(static_cast<int>(scales[i] * 100)) +
                            "%: cut short: " + r[i].cut;
        }
        if (s.expect_fit && !fits)
            ++failures;
        report << "| " << s.id << (s.expect_fit ? "" : " (made to overflow)") << " | " << s.width
               << " x " << s.height << " |";
        for (const Result& each : r)
            report << " " << each.needs << (each.needs > s.height ? " (does not fit)" : "") << " |";
        report << " " << first.region[0] << " | " << first.region[1] << " | " << first.region[2]
               << " | " << first.flex << " " << first.curves << " | "
               << (too_wide.empty() ? "none" : too_wide) << " |\n";
        details << "\n## " << s.id << " (" << s.width << " x " << s.height << "): " << s.what
                << ", at 100%\n"
                << first.detail;
        int nameless = 0;
        spoken << "\n## " << s.id << "\n\n| Role | Name |\n| --- | --- |\n";
        for (const Spoken& n : first.names) {
            spoken << "| " << n.role << " | " << (n.nameless ? "! " : "") << n.name << " |\n";
            nameless += n.nameless;
        }
        details << "\nAccessibility: " << first.names.size() << " controls, " << nameless
                << " with no name of their own.\n";
    }
    report << "\n## Contrast\n\nWCAG 2.2 AA: text 4.5:1 (large text 3:1); curves, outlines and "
              "other graphics that carry meaning 3:1. Windows' contrast themes are checked on a "
              "host, not here.\n\n| Colour | On | Needs | Ratio |\n| --- | --- | --- | --- |\n";
    const struct {
        const char* name;
        COLORREF fore, back;
        const char* on;
        double needs;
    } pairs[] = {
        {"Window text", GetSysColor(COLOR_WINDOWTEXT), GetSysColor(COLOR_WINDOW), "window", 4.5},
        {"Grey text (COLOR_GRAYTEXT)", GetSysColor(COLOR_GRAYTEXT), GetSysColor(COLOR_WINDOW),
         "window", 4.5},
        {"Playing side's outline (highlight)", GetSysColor(COLOR_HIGHLIGHT),
         GetSysColor(COLOR_WINDOW), "window", 3},
        {"Curve 1 (highlight)", GetSysColor(COLOR_HIGHLIGHT), GetSysColor(COLOR_WINDOW), "plot", 3},
        {"Curve 2 (orange)", RGB(202, 80, 16), GetSysColor(COLOR_WINDOW), "plot", 3},
        {"Curve 3 (green)", RGB(16, 124, 16), GetSysColor(COLOR_WINDOW), "plot", 3},
        {"Grid (COLOR_3DLIGHT), decoration only", GetSysColor(COLOR_3DLIGHT),
         GetSysColor(COLOR_WINDOW), "plot", 0},
    };
    for (const auto& pr : pairs) {
        char ratio[48];
        const double r = contrast(pr.fore, pr.back);
        std::snprintf(ratio, sizeof ratio, "%.1f:1%s", r,
                      pr.needs > 0 && r + 0.05 < pr.needs ? " (below)" : "");
        char needs[16];
        std::snprintf(needs, sizeof needs, pr.needs > 0 ? "%.1f:1" : "none", pr.needs);
        report << "| " << pr.name << " | " << pr.on << " | " << needs << " | " << ratio << " |\n";
    }
    report << details.str();
    std::ofstream(folder / "sizes-windows.md") << report.str();
    std::ofstream(folder / "accessibility-windows.md") << spoken.str();
    std::fputs(report.str().c_str(), stdout);
    std::fputs(spoken.str().c_str(), stdout);
    std::printf("\n%d mock-ups meant to fit do not, at one scale or more; pictures, "
                "sizes-windows.md and accessibility-windows.md in %s\n",
                failures, folder.string().c_str());
    if (annotations)
        annotations->Release();
    CoUninitialize();
    return failures ? 1 : 0;
}
