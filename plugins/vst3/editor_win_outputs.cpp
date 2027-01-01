// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-20: Speakers' list of outputs on Windows (editor_win_outputs.hpp).
#include "editor_win_target.hpp"

#include "editor_win_outputs.hpp"

#include "editor_win.hpp"
#include "editor_win_resources.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace convolver::vst3::win {
namespace {
using resources::blend;
using resources::wide;

// In units of 1/96 inch.
constexpr double row_padding = 5, side = 8, bar_high = 8, check_mark = 20;
// The level's bar, and in a column beside Response (EDGE-2), where the words
// after it need the room.
constexpr double level_bar = 110, short_bar = 72, short_row = 490;

int width_of(HFONT font, const std::wstring& text) {
    const HDC dc = GetDC(nullptr);
    const HGDIOBJ old = SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    return size.cx;
}

void check(HWND box, bool on) {
    const WPARAM state = on ? BST_CHECKED : BST_UNCHECKED;
    if (SendMessageW(box, BM_GETCHECK, 0, 0) != static_cast<LRESULT>(state))
        SendMessageW(box, BM_SETCHECK, state, 0);
}

void fill(HDC dc, const RECT& r, COLORREF colour) {
    SetDCBrushColor(dc, colour);
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
} // namespace

OutputsList::~OutputsList() {
    detach();
    if (chosen_)
        DeleteObject(chosen_);
}

void OutputsList::register_class(HMODULE module) {
    WNDCLASSEXW list{};
    list.cbSize = sizeof list;
    list.style = CS_HREDRAW | CS_VREDRAW;
    list.lpfnWndProc = window_proc;
    list.hInstance = module;
    list.hCursor =
        LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW, wide without UNICODE.
    list.lpszClassName = outputs_class;
    RegisterClassExW(&list);
}

void OutputsList::unregister_class(HMODULE module) {
    UnregisterClassW(outputs_class, module);
}

void OutputsList::attach(HWND window, Hooks hooks) {
    detach();
    hwnd_ = window;
    hooks_ = std::move(hooks);
    if (hwnd_)
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
}

void OutputsList::detach() {
    if (hwnd_ && IsWindow(hwnd_))
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
    hwnd_ = nullptr;
    hooks_ = {};
    rows_.clear(); // The buttons go with the list.
    content_ = {};
    scroll_ = 0;
}

int OutputsList::px(double units) const {
    return static_cast<int>(std::lround(units * scale_));
}

int OutputsList::font_line(HFONT font) const {
    const HDC dc = GetDC(nullptr);
    const HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    return metrics.tmHeight;
}

// The title's line, the level's and the details'.
int OutputsList::row_height() const {
    return 2 * px(row_padding) + std::max(font_line(fonts_.title), px(17)) + px(2) +
           2 * font_line(fonts_.words) + px(2);
}

int OutputsList::natural_height(std::size_t rows) const {
    return rows == 0 ? 0
                     : static_cast<int>(rows) * row_height() + 2 * GetSystemMetrics(SM_CYBORDER);
}

void OutputsList::set_style(const Fonts& fonts, double scale, bool contrast) {
    const int before = fonts_.title ? row_height() : 0;
    fonts_ = fonts;
    scale_ = scale;
    if (before > 0) // The same rows in view at another scale.
        scroll_ = MulDiv(scroll_, row_height(), before);
    contrast_ = contrast;
    make_brush();
    for (const Row& row : rows_) {
        SendMessageW(row.select, WM_SETFONT, reinterpret_cast<WPARAM>(fonts_.title), FALSE);
        for (HWND box : {row.mute, row.solo})
            SendMessageW(box, WM_SETFONT, reinterpret_cast<WPARAM>(fonts_.box), FALSE);
    }
    place();
}

void OutputsList::make_brush() {
    if (chosen_)
        DeleteObject(chosen_);
    chosen_ = CreateSolidBrush(back(selected_));
}

// The selected row's tint; in high contrast its radio button alone tells it.
COLORREF OutputsList::back(std::size_t i) const {
    const COLORREF window = GetSysColor(COLOR_WINDOW);
    return i == selected_ && !contrast_ ? blend(GetSysColor(COLOR_HIGHLIGHT), window, 0.1) : window;
}

void OutputsList::make_rows(std::size_t count) {
    while (rows_.size() > count) {
        for (HWND button : {rows_.back().select, rows_.back().mute, rows_.back().solo}) {
            if (!button)
                continue;
            hooks_.closing(button);
            DestroyWindow(button);
        }
        rows_.pop_back();
    }
    while (rows_.size() < count) {
        const int id = outputs_first + output_stride * static_cast<int>(rows_.size());
        const DWORD style = WS_VISIBLE | WS_TABSTOP | BS_NOTIFY;
        Row row;
        row.select = hooks_.make(hwnd_, L"", style | BS_RADIOBUTTON, id + output_select);
        row.mute =
            hooks_.make(hwnd_, wide(view::words::mute), style | BS_AUTOCHECKBOX, id + output_mute);
        row.solo =
            hooks_.make(hwnd_, wide(view::words::solo), style | BS_AUTOCHECKBOX, id + output_solo);
        SendMessageW(row.select, WM_SETFONT, reinterpret_cast<WPARAM>(fonts_.title), FALSE);
        // PLUG-125: Tab reaches a radio button without choosing it.
        SendMessageW(row.select, BM_SETDONTCLICK, TRUE, 0);
        for (HWND box : {row.mute, row.solo})
            SendMessageW(box, WM_SETFONT, reinterpret_cast<WPARAM>(fonts_.box), FALSE);
        rows_.push_back(std::move(row));
    }
}

void OutputsList::show(const view::OutputsContent& content, std::size_t selected) {
    if (!hwnd_)
        return;
    const bool resized = content.rows.size() != rows_.size();
    const auto before = std::exchange(content_, content);
    const std::size_t was = std::exchange(selected_, selected);
    make_rows(content_.rows.size());
    if (was != selected_)
        make_brush();
    const int high = row_height();
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        Row& row = rows_[i];
        const auto& o = content_.rows[i];
        const bool fresh = i >= before.rows.size() || row.described.empty();
        const bool renamed = fresh || before.rows[i].title != o.title;
        if (renamed) {
            SetWindowTextW(row.select, wide(o.title).c_str());
            hooks_.describe(row.mute, wide(o.mute_label), wide(view::mute_help));
            hooks_.describe(row.solo, wide(o.solo_label), wide(view::solo_help));
        }
        // What is painted beside it, for screen readers and its tooltip.
        const std::wstring more =
            wide(o.level + (o.level.empty() || o.details.empty() ? "" : "\n") + o.details);
        if (renamed || more != row.described)
            hooks_.describe(row.select, wide(o.title), more);
        row.described = more;
        if ((SendMessageW(row.select, BM_GETCHECK, 0, 0) == BST_CHECKED) != (i == selected_)) {
            SendMessageW(row.select, BM_SETCHECK, i == selected_ ? BST_CHECKED : BST_UNCHECKED, 0);
            // Windows takes a cleared one out of the Tab order (PLUG-125).
            SetWindowLongW(row.select, GWL_STYLE,
                           GetWindowLongW(row.select, GWL_STYLE) | WS_TABSTOP);
        }
        check(row.mute, o.muted);
        check(row.solo, o.soloed);
        const bool turned = (i == was) != (i == selected_);
        if (fresh || turned || before.rows[i] != o) {
            RECT area;
            GetClientRect(hwnd_, &area);
            area.top = static_cast<int>(i) * high - scroll_;
            area.bottom = area.top + high;
            // The buttons too when the colour behind them changes.
            RedrawWindow(hwnd_, &area, nullptr,
                         RDW_INVALIDATE | (turned ? RDW_ALLCHILDREN : RDW_NOCHILDREN));
        }
    }
    if (resized)
        place();
}

void OutputsList::place() {
    if (!hwnd_)
        return;
    const int high = row_height();
    const int whole = high * static_cast<int>(rows_.size());
    // The scroll bar first: it takes from the width.
    for (int pass = 0; pass < 2; ++pass) {
        RECT room;
        GetClientRect(hwnd_, &room);
        scroll_ = std::clamp(scroll_, 0, std::max<int>(whole - room.bottom, 0));
        SCROLLINFO info{};
        info.cbSize = sizeof info;
        info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        info.nMax = std::max(whole - 1, 0);
        info.nPage = static_cast<UINT>(std::max<LONG>(room.bottom, 0));
        info.nPos = scroll_;
        SetScrollInfo(hwnd_, SB_VERT, &info, TRUE);
    }
    RECT room;
    GetClientRect(hwnd_, &room);
    const int line = std::max(font_line(fonts_.title), px(17));
    const int mute_wide = width_of(fonts_.box, wide(view::words::mute)) + px(check_mark);
    const int solo_wide = width_of(fonts_.box, wide(view::words::solo)) + px(check_mark);
    const int solo_left = room.right - px(side) - solo_wide;
    const int mute_left = solo_left - px(12) - mute_wide;
    HDWP moved = BeginDeferWindowPos(static_cast<int>(3 * rows_.size()));
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        const int y = static_cast<int>(i) * high - scroll_ + px(row_padding);
        const auto put = [&](HWND button, int x, int w) {
            const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS;
            if (moved)
                moved = DeferWindowPos(moved, button, nullptr, x, y, w, line, flags);
            if (!moved)
                SetWindowPos(button, nullptr, x, y, w, line, flags);
        };
        put(rows_[i].select, px(side), std::max(mute_left - px(side + 8), 0));
        put(rows_[i].mute, mute_left, mute_wide);
        put(rows_[i].solo, solo_left, solo_wide);
    }
    if (moved)
        EndDeferWindowPos(moved);
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void OutputsList::scroll_to(int y) {
    RECT room;
    GetClientRect(hwnd_, &room);
    const int whole = row_height() * static_cast<int>(rows_.size());
    y = std::clamp(y, 0, std::max<int>(whole - room.bottom, 0));
    if (y == scroll_)
        return;
    scroll_ = y;
    place();
}

std::size_t OutputsList::row_of(HWND control) const {
    return static_cast<std::size_t>(
        std::ranges::find_if(rows_,
                             [&](const Row& r) {
                                 return control && (r.select == control || r.mute == control ||
                                                    r.solo == control);
                             }) -
        rows_.begin());
}

void OutputsList::reveal(HWND control) {
    reveal_row(row_of(control));
}

void OutputsList::reveal_selected() {
    reveal_row(selected_);
}

void OutputsList::reveal_row(std::size_t i) {
    if (!hwnd_ || i >= rows_.size())
        return;
    RECT room;
    GetClientRect(hwnd_, &room);
    const int high = row_height(), top = static_cast<int>(i) * high;
    if (top < scroll_ || room.bottom < high)
        scroll_to(top);
    else if (top + high > scroll_ + room.bottom)
        scroll_to(top + high - room.bottom);
}

void OutputsList::paint_row(HDC dc, const RECT& row, std::size_t i) const {
    const auto& o = content_.rows[i];
    const COLORREF text = GetSysColor(COLOR_WINDOWTEXT), under = back(i);
    const COLORREF grey = contrast_ ? text : GetSysColor(COLOR_GRAYTEXT);
    fill(dc, row, under);
    if (i > 0) {
        const RECT line{row.left, row.top, row.right, row.top + std::max(px(1), 1)};
        fill(dc, line, contrast_ ? text : blend(text, under, 0.12));
    }
    const int words_line = font_line(fonts_.words);
    const int left = row.left + px(side) + px(18); // Under the title's words.
    const int right = row.right - px(side);
    int y = row.top + px(row_padding) + std::max(font_line(fonts_.title), px(17)) + px(2);
    // The level now as a filled bar, the peak as a mark on it.
    const int wide_bar = px(row.right - row.left < px(short_row) ? short_bar : level_bar);
    const int high_bar = px(bar_high);
    const int bar_top = y + (words_line - high_bar) / 2;
    const RECT bar{left, bar_top, left + wide_bar, bar_top + high_bar};
    fill(dc, bar, contrast_ ? under : blend(text, under, 0.12));
    const COLORREF level = contrast_ ? GetSysColor(COLOR_HIGHLIGHT) : RGB(16, 124, 16);
    if (o.bar > 0) {
        RECT part = bar;
        part.right = part.left + std::max(static_cast<int>(std::lround(o.bar * wide_bar)), 1);
        fill(dc, part, level);
    }
    if (o.bar_peak > 0) {
        const int mark = std::max(px(2), 1);
        const int at = bar.left + static_cast<int>(std::lround(o.bar_peak * (wide_bar - mark)));
        fill(dc, RECT{at, bar.top, at + mark, bar.bottom}, text);
    }
    if (contrast_)
        FrameRect(dc, &bar, GetSysColorBrush(COLOR_WINDOWTEXT));
    SetBkMode(dc, TRANSPARENT);
    const HGDIOBJ old = SelectObject(dc, fonts_.words);
    const auto say = [&](const std::string& words, int x, int top, COLORREF colour) {
        RECT area{x, top, right, top + words_line};
        SetTextColor(dc, colour);
        const std::wstring said = wide(words);
        DrawTextW(dc, said.c_str(), static_cast<int>(said.size()), &area,
                  DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    };
    say(o.level, bar.right + px(8), y, o.active ? text : grey);
    say(o.details, left, y + words_line + px(2), grey);
    SelectObject(dc, old);
}

void OutputsList::paint(HDC dc, const RECT& all) const {
    fill(dc, all, GetSysColor(COLOR_WINDOW));
    const int high = row_height();
    for (std::size_t i = 0; i < content_.rows.size(); ++i) {
        const int top = static_cast<int>(i) * high - scroll_;
        if (top >= all.bottom)
            break;
        if (top + high > 0)
            paint_row(dc, RECT{all.left, top, all.right, top + high}, i);
    }
}

LRESULT CALLBACK OutputsList::window_proc(HWND window, UINT message, WPARAM w, LPARAM l) try {
    auto* list = reinterpret_cast<OutputsList*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!list || list->hwnd_ != window)
        return DefWindowProcW(window, message, w, l);
    return list->handle(message, w, l);
} catch (...) { // ROBUST-21: nothing escapes into the host's message loop.
    return DefWindowProcW(window, message, w, l);
}

LRESULT OutputsList::handle(UINT message, WPARAM w, LPARAM l) {
    const HWND window = hwnd_;
    switch (message) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        const HDC dc = BeginPaint(hwnd_, &ps);
        RECT all;
        GetClientRect(hwnd_, &all);
        // Drawn off screen, then copied, so a level does not flicker.
        const HDC off = CreateCompatibleDC(dc);
        const HBITMAP bitmap = CreateCompatibleBitmap(dc, all.right, all.bottom);
        if (off && bitmap) {
            const HGDIOBJ old = SelectObject(off, bitmap);
            paint(off, all);
            BitBlt(dc, 0, 0, all.right, all.bottom, off, 0, 0, SRCCOPY);
            SelectObject(off, old);
        } else {
            paint(dc, all);
        }
        if (bitmap)
            DeleteObject(bitmap);
        if (off)
            DeleteDC(off);
        EndPaint(hwnd_, &ps);
        return 0;
    }
    case WM_SIZE:
        place();
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        const std::size_t i = row_of(reinterpret_cast<HWND>(l));
        const auto dc = reinterpret_cast<HDC>(w);
        SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
        SetBkColor(dc, back(i));
        return reinterpret_cast<LRESULT>(
            i == selected_ && chosen_ ? chosen_ : GetSysColorBrush(COLOR_WINDOW));
    }
    case WM_LBUTTONDOWN: {
        // A click anywhere on a row selects it. The focus moves first, so
        // what was typed for the row before is set for that row.
        const std::size_t i = static_cast<std::size_t>(
            std::max(static_cast<short>(HIWORD(l)) + scroll_, 0) / std::max(row_height(), 1));
        if (i >= rows_.size())
            break;
        SendMessageW(rows_[i].select, BM_CLICK, 0, 0);
        return 0;
    }
    case WM_COMMAND: {
        const std::size_t i = row_of(reinterpret_cast<HWND>(l));
        if (HIWORD(w) != BN_CLICKED || i >= content_.rows.size())
            return 0;
        const std::size_t output = content_.rows[i].output;
        const int part = (LOWORD(w) - outputs_first) % output_stride;
        const HWND button = reinterpret_cast<HWND>(l);
        const bool on = SendMessageW(button, BM_GETCHECK, 0, 0) == BST_CHECKED;
        // Copied: a host told of the edit may close the window, hooks included.
        const Hooks act = hooks_;
        if (part == output_select)
            act.select(output);
        else if (part == output_mute)
            act.mute(output, on);
        else
            act.solo(output, on);
        return 0;
    }
    case WM_VSCROLL: {
        SCROLLINFO info{};
        info.cbSize = sizeof info;
        info.fMask = SIF_ALL;
        GetScrollInfo(hwnd_, SB_VERT, &info);
        const int page = static_cast<int>(info.nPage);
        switch (LOWORD(w)) {
        case SB_LINEUP:
            scroll_to(scroll_ - row_height());
            break;
        case SB_LINEDOWN:
            scroll_to(scroll_ + row_height());
            break;
        case SB_PAGEUP:
            scroll_to(scroll_ - page);
            break;
        case SB_PAGEDOWN:
            scroll_to(scroll_ + page);
            break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION:
            scroll_to(info.nTrackPos);
            break;
        default:
            break;
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        // At either end the wheel goes on to what holds the list.
        const int before = scroll_;
        UINT lines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        const int step = lines == WHEEL_PAGESCROLL
                             ? row_height()
                             : static_cast<int>(lines) * font_line(fonts_.box);
        scroll_to(scroll_ - MulDiv(GET_WHEEL_DELTA_WPARAM(w), step, WHEEL_DELTA));
        if (scroll_ != before)
            return 0;
        break;
    }
    case WM_KEYDOWN: // The focus falls here when its row goes (PLUG-125): Tab leaves.
        return SendMessageW(GetParent(window), message, w, l);
    default:
        break;
    }
    return DefWindowProcW(window, message, w, l);
}
} // namespace convolver::vst3::win
