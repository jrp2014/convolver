// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2 step 7: the Response plot on Windows (editor_win_plot.hpp).
#include "editor_win_target.hpp"

#include "editor_win_plot.hpp"

#include "editor_win.hpp"
#include "editor_win_resources.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

namespace convolver::vst3::win {
namespace {
using namespace convolver::view;
using resources::blend;
using resources::wide;

int round_px(double v) {
    return static_cast<int>(std::lround(v));
}

// A pen that is deleted with its holder.
class Pen {
  public:
    Pen(COLORREF colour, int width, const std::vector<double>& dashes, double scale) {
        LOGBRUSH brush{BS_SOLID, colour, 0};
        if (dashes.empty()) {
            pen_ = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND,
                                static_cast<DWORD>(std::max(width, 1)), &brush, 0, nullptr);
        } else {
            std::vector<DWORD> styles;
            for (const double d : dashes)
                styles.push_back(static_cast<DWORD>(std::max(1, round_px(d * scale))));
            pen_ = ExtCreatePen(PS_GEOMETRIC | PS_USERSTYLE | PS_ENDCAP_FLAT | PS_JOIN_ROUND,
                                static_cast<DWORD>(std::max(width, 1)), &brush,
                                static_cast<DWORD>(styles.size()), styles.data());
        }
    }
    ~Pen() {
        if (pen_)
            DeleteObject(pen_);
    }
    Pen(const Pen&) = delete;
    Pen& operator=(const Pen&) = delete;
    HPEN get() const {
        return pen_;
    }

  private:
    HPEN pen_ = nullptr;
};

// Selects an object into a DC for a scope.
class Selected {
  public:
    Selected(HDC dc, HGDIOBJ object) : dc_(dc), old_(SelectObject(dc, object)) {}
    ~Selected() {
        SelectObject(dc_, old_);
    }
    Selected(const Selected&) = delete;
    Selected& operator=(const Selected&) = delete;

  private:
    HDC dc_;
    HGDIOBJ old_;
};

void line(HDC dc, int x0, int y0, int x1, int y1) {
    MoveToEx(dc, x0, y0, nullptr);
    LineTo(dc, x1, y1);
}
} // namespace

ResponsePlot::~ResponsePlot() {
    detach();
}

void ResponsePlot::register_class(HMODULE module) {
    WNDCLASSEXW plot{};
    plot.cbSize = sizeof plot;
    plot.style = CS_HREDRAW | CS_VREDRAW;
    plot.lpfnWndProc = window_proc;
    plot.hInstance = module;
    plot.hCursor =
        LoadCursorW(nullptr, MAKEINTRESOURCEW(32515)); // IDC_CROSS, wide without UNICODE.
    plot.lpszClassName = plot_class;
    RegisterClassExW(&plot);
}

void ResponsePlot::unregister_class(HMODULE module) {
    UnregisterClassW(plot_class, module);
}

void ResponsePlot::attach(HWND window, Hooks hooks) {
    detach();
    hwnd_ = window;
    hooks_ = std::move(hooks);
    if (hwnd_)
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
}

void ResponsePlot::detach() {
    if (hwnd_ && IsWindow(hwnd_))
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
    hwnd_ = nullptr;
    hooks_ = {};
    focused_ = false;
}

void ResponsePlot::set_style(HFONT font, double scale, bool contrast) {
    font_ = font;
    scale_ = scale;
    contrast_ = contrast;
    if (hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void ResponsePlot::show(const ResponseContent& content) {
    const bool same_axes = !content_.panels.empty() && !content.panels.empty() &&
                           content_.view == content.view &&
                           content_.panels.front().x == content.panels.front().x;
    content_ = content;
    if (!same_axes)
        cursor_x_ = std::numeric_limits<double>::quiet_NaN();
    if (hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void ResponsePlot::set_cursor_wanted(bool wanted) {
    if (wanted == wanted_)
        return;
    wanted_ = wanted;
    changed();
}

bool ResponsePlot::cursor_shown() const {
    return (wanted_ || focused_) && !content_.panels.empty();
}

double ResponsePlot::cursor() const {
    if (content_.panels.empty())
        return std::numeric_limits<double>::quiet_NaN();
    const auto& x = content_.panels.front().x;
    return cursor_step(content_, std::isfinite(cursor_x_) ? cursor_x_ : x.value_at(0.5), 0);
}

void ResponsePlot::move_cursor(double x) {
    cursor_x_ = x;
    changed();
}

void ResponsePlot::changed() {
    if (hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
    if (hooks_.cursor_changed)
        hooks_.cursor_changed();
}

LRESULT CALLBACK ResponsePlot::window_proc(HWND window, UINT message, WPARAM w, LPARAM l) try {
    auto* plot = reinterpret_cast<ResponsePlot*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!plot || plot->hwnd_ != window)
        return DefWindowProcW(window, message, w, l);
    return plot->handle(message, w, l);
} catch (...) { // ROBUST-21: nothing escapes into the host's message loop.
    return DefWindowProcW(window, message, w, l);
}

int ResponsePlot::text_width(HDC dc, const std::wstring& text) const {
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    return size.cx;
}

// The curves' colours in CurveColour's order: the system's highlight for
// the first, then fixed colours that keep 3:1 against the window's white;
// the Decay view's bands, shades of one blue. In high contrast, the
// window's text colour, the line patterns telling curves apart.
COLORREF ResponsePlot::colour(CurveColour c, std::size_t shade) const {
    if (contrast_)
        return GetSysColor(COLOR_WINDOWTEXT);
    switch (c) {
    case CurveColour::accent:
        return GetSysColor(COLOR_HIGHLIGHT);
    case CurveColour::orange:
        return RGB(196, 89, 17);
    case CurveColour::green:
        return RGB(16, 124, 16);
    case CurveColour::purple:
        return RGB(135, 100, 184);
    case CurveColour::pink:
        return RGB(191, 0, 119);
    case CurveColour::teal:
        return RGB(0, 120, 124);
    case CurveColour::brown:
        return RGB(142, 86, 46);
    case CurveColour::grey:
        return RGB(105, 112, 120);
    case CurveColour::text:
        return GetSysColor(COLOR_WINDOWTEXT);
    case CurveColour::band:
        break;
    }
    return blend(GetSysColor(COLOR_WINDOW), RGB(0, 90, 158),
                 std::min(0.1 * static_cast<double>(shade), 0.6));
}

void ResponsePlot::draw_swatch(HDC dc, const RECT& r, CurveColour c, LineDash dash,
                               std::size_t shade) const {
    const Pen pen(colour(c, shade), std::max(1, round_px(2 * scale_)), dash_pattern(dash), scale_);
    Selected chosen(dc, pen.get());
    const int y = (r.top + r.bottom) / 2;
    line(dc, r.left + 1, y, r.right - 1, y);
}

// Where each panel's curves go, as on macOS: the room the axes' labels and
// the curves' end labels leave, split by each panel's share, each panel's
// title on the line above it.
std::vector<RECT> ResponsePlot::panel_rects(HDC dc, const RECT& all) const {
    std::vector<RECT> rects;
    if (content_.panels.empty())
        return rects;
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    const int text_line = metrics.tmHeight;
    int left = 0, right = 0;
    for (const auto& p : content_.panels) {
        for (const auto& t : p.y.ticks)
            left = std::max(left, text_width(dc, wide(t.label)));
        for (const auto& k : p.curves)
            if (k.named)
                right = std::max(right, text_width(dc, wide(k.label)));
    }
    left += round_px(12 * scale_);
    // Up, and with the spaces paint() leaves rounded as it rounds them, so
    // that a name given its own width is never a pixel short of it.
    right = static_cast<int>(std::ceil(
                end_label_room(right / scale_, (all.right - all.left) / scale_) * scale_ - 1e-6)) +
            2 * round_px(6 * scale_) + round_px(end_label_sample * scale_);
    const int gap = round_px(10 * scale_), top = round_px(4 * scale_),
              bottom = text_line + round_px(6 * scale_);
    const RECT inside{all.left + left, all.top + top, all.right - right, all.bottom - bottom};
    double shares = 0;
    for (const auto& p : content_.panels)
        shares += p.share;
    const int gaps = gap * static_cast<int>(content_.panels.size() - 1);
    double y = inside.top;
    for (const auto& p : content_.panels) {
        const double weight =
            shares > 0 ? p.share / shares : 1.0 / static_cast<double>(content_.panels.size());
        const double h = (inside.bottom - inside.top - gaps) * weight;
        rects.push_back(RECT{inside.left, round_px(y) + text_line, inside.right, round_px(y + h)});
        y += h + gap;
    }
    return rects;
}

void ResponsePlot::paint(HDC dc, const RECT& all) const {
    const COLORREF back = GetSysColor(COLOR_WINDOW);
    const COLORREF text_colour = GetSysColor(COLOR_WINDOWTEXT);
    const COLORREF grey = contrast_ ? text_colour : GetSysColor(COLOR_GRAYTEXT);
    const COLORREF grid = contrast_ ? text_colour : blend(text_colour, back, 0.15);
    FillRect(dc, &all, GetSysColorBrush(COLOR_WINDOW));
    SetBkMode(dc, TRANSPARENT);
    std::optional<Selected> font;
    if (font_)
        font.emplace(dc, font_);
    {
        Selected pen(dc, GetStockObject(DC_PEN));
        Selected brush(dc, GetStockObject(HOLLOW_BRUSH));
        SetDCPenColor(dc, contrast_ ? text_colour : GetSysColor(COLOR_3DSHADOW));
        Rectangle(dc, all.left, all.top, all.right, all.bottom);
    }
    if (!content_.message.empty() || content_.panels.empty()) {
        RECT room{all.left + round_px(24 * scale_), all.top, all.right - round_px(24 * scale_),
                  all.bottom};
        const std::wstring message = wide(content_.message);
        RECT measured = room;
        DrawTextW(dc, message.c_str(), -1, &measured, DT_CENTER | DT_WORDBREAK | DT_CALCRECT);
        const int h = measured.bottom - measured.top;
        room.top = (all.top + all.bottom - h) / 2;
        room.bottom = room.top + h;
        SetTextColor(dc, grey);
        DrawTextW(dc, message.c_str(), -1, &room, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
        return;
    }
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    const int text_line = metrics.tmHeight;
    const auto label = [&](const std::wstring& words, int x, int y, COLORREF c, bool halo) {
        if (halo) {
            const int margin = round_px(2 * scale_);
            const RECT under{x - margin, y, x + text_width(dc, words) + margin, y + text_line};
            FillRect(dc, &under, GetSysColorBrush(COLOR_WINDOW));
        }
        SetTextColor(dc, c);
        TextOutW(dc, x, y, words.c_str(), static_cast<int>(words.size()));
    };
    const auto rects = panel_rects(dc, all);
    for (std::size_t n = 0; n < content_.panels.size(); ++n) {
        const auto& p = content_.panels[n];
        const RECT r = rects[n];
        const double w = r.right - r.left, h = r.bottom - r.top;
        const auto px = [&](double x) { return round_px(r.left + p.x.fraction(x) * w); };
        const auto py = [&](double y) { return round_px(r.bottom - p.y.fraction(y) * h); };
        label(wide(p.y.title), r.left, r.top - text_line - 1, grey, false);
        {
            Selected pen(dc, GetStockObject(DC_PEN));
            for (const auto& t : p.y.ticks) {
                const int y = py(t.value);
                SetDCPenColor(dc, t.heavy ? blend(text_colour, back, 0.45) : grid);
                line(dc, r.left, y, r.right, y);
                if (!t.label.empty()) {
                    const auto words = wide(t.label);
                    label(words, r.left - round_px(6 * scale_) - text_width(dc, words),
                          y - text_line / 2, grey, false);
                }
            }
            SetDCPenColor(dc, grid);
            for (const auto& t : p.x.ticks) {
                const int x = px(t.value);
                line(dc, x, r.top, x, r.bottom);
            }
            // The labels under the last panel. The room beside the curves'
            // end labels is free there, so the last can stay under its line.
            if (n + 1 == content_.panels.size()) {
                std::vector<double> centres, widths;
                for (const auto& t : p.x.ticks) {
                    centres.push_back(px(t.value));
                    widths.push_back(text_width(dc, wide(t.label)));
                }
                const auto places = axis_label_places(centres, widths, 4 * scale_,
                                                      r.left - 4 * scale_, all.right - 4 * scale_);
                for (std::size_t i = 0; i < places.size(); ++i)
                    if (places[i])
                        label(wide(p.x.ticks[i].label), round_px(*places[i]),
                              r.bottom + round_px(3 * scale_), grey, false);
            }
            Selected brush(dc, GetStockObject(HOLLOW_BRUSH));
            Rectangle(dc, r.left, r.top, r.right + 1, r.bottom + 1);
        }
        // The curves, clipped to the panel; a NaN breaks the line.
        std::vector<int> ends;
        std::vector<const PlotCurve*> labelled;
        {
            const int saved = SaveDC(dc);
            IntersectClipRect(dc, r.left, r.top, r.right + 1, r.bottom + 1);
            for (const auto& k : p.curves) {
                const COLORREF c = k.faint && !contrast_
                                       ? blend(colour(k.colour, k.shade), back, 0.4)
                                       : colour(k.colour, k.shade);
                const Pen pen(c, round_px(k.width * scale_), dash_pattern(k.dash), scale_);
                Selected chosen(dc, pen.get());
                std::vector<POINT> points;
                std::optional<int> end;
                const auto flush = [&] {
                    if (points.size() > 1)
                        Polyline(dc, points.data(), static_cast<int>(points.size()));
                    points.clear();
                };
                for (std::size_t i = 0; i < k.x.size(); ++i) {
                    if (!std::isfinite(k.y[i])) {
                        flush();
                        continue;
                    }
                    const int y = std::clamp(py(k.y[i]), static_cast<int>(r.top) - 2,
                                             static_cast<int>(r.bottom) + 2);
                    points.push_back(POINT{px(k.x[i]), y});
                    end = y;
                }
                flush();
                if (end && !k.label.empty() && k.named) {
                    ends.push_back(*end - text_line / 2);
                    labelled.push_back(&k);
                }
            }
            RestoreDC(dc, saved);
        }
        // Each curve's label at its end, kept apart and above the axis's.
        std::vector<double> wanted(ends.begin(), ends.end());
        const auto at =
            spread_labels(wanted, text_line, r.top - text_line / 2.0, r.bottom - text_line);
        // PLUG-123: in the text colour, after a sample of the curve's line.
        for (std::size_t i = 0; i < labelled.size(); ++i) {
            const auto& k = *labelled[i];
            const int x = r.right + round_px(6 * scale_), y = round_px(at[i]);
            // draw_swatch() leaves a pixel each side: the line is 12 units.
            draw_swatch(dc, RECT{x - 1, y, x + round_px(12 * scale_) + 1, y + text_line}, k.colour,
                        k.dash, k.shade);
            // PLUG-132: whole, or ending in an ellipsis before the plot's edge.
            RECT room{x + round_px(end_label_sample * scale_), y, all.right - round_px(6 * scale_),
                      y + text_line};
            SetTextColor(dc, text_colour);
            DrawTextW(dc, wide(k.label).c_str(), -1, &room,
                      DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        }
        // The landmarks: a dashed line with its words at the top for a
        // crossover; a ring at the point with its words beside it.
        int mark_row = r.top + round_px(2 * scale_);
        std::vector<PlotBox> taken; // The words and rings drawn.
        const auto put = [&](const std::wstring& words, int left, int top, int width) {
            label(words, left, top, text_colour, true);
            taken.push_back({static_cast<double>(left), static_cast<double>(top),
                             static_cast<double>(width), static_cast<double>(text_line)});
        };
        const auto put_ring = [&](int x, int y) {
            const int ring = round_px(3 * scale_);
            const Pen pen(text_colour, std::max(1, round_px(1.5 * scale_)), {}, scale_);
            Selected chosen(dc, pen.get());
            Selected hollow(dc, GetStockObject(HOLLOW_BRUSH));
            Ellipse(dc, x - ring, y - ring, x + ring + 1, y + ring + 1);
            taken.push_back({static_cast<double>(x - ring), static_cast<double>(y - ring),
                             2. * ring + 1, 2. * ring + 1});
        };
        const auto level_at = [&](double y) {
            return std::clamp(py(y), static_cast<int>(r.top), static_cast<int>(r.bottom));
        };
        for (const auto& m : p.marks) {
            const int x = px(m.x);
            const auto words = wide(m.text);
            const int tw = text_width(dc, words);
            if (!m.y) {
                const Pen dashed(grey, 1, {3, 3}, scale_);
                Selected chosen(dc, dashed.get());
                line(dc, x, r.top, x, r.bottom);
                const int gap = round_px(4 * scale_);
                const int left = x + gap + tw > r.right ? x - gap - tw : x + gap;
                put(words, left, mark_row, tw);
                mark_row += text_line;
                continue;
            }
            const int y = level_at(*m.y);
            put_ring(x, y);
            // Clear of the ring at every scale, its background too.
            const int gap = round_px(6 * scale_);
            const int left = x + gap + tw > r.right ? x - gap - tw : x + gap;
            const int top =
                std::clamp(y - text_line - round_px(2 * scale_), static_cast<int>(r.top),
                           static_cast<int>(r.bottom) - text_line);
            put(words, left, top, tw);
        }
        // EDGE-2: and those a wide plot has room for.
        if (w < wide_marks_width * scale_)
            continue;
        std::vector<double> widths;
        for (const auto& m : p.wide_marks)
            widths.push_back(text_width(dc, wide(m.text)));
        const auto places =
            wide_mark_places(p, {static_cast<double>(r.left), static_cast<double>(r.top), w, h},
                             taken, widths, text_line, 6 * scale_);
        for (std::size_t i = 0; i < places.size(); ++i) {
            if (!places[i])
                continue;
            const auto& m = p.wide_marks[i];
            if (m.y)
                put_ring(px(m.x), level_at(*m.y));
            label(wide(m.text), round_px(places[i]->left), round_px(places[i]->top), text_colour,
                  true);
        }
    }
    // The cursor, across every panel.
    if (cursor_shown()) {
        const double x = cursor();
        Selected pen(dc, GetStockObject(DC_PEN));
        SetDCPenColor(dc, text_colour);
        for (std::size_t n = 0; n < content_.panels.size(); ++n) {
            const RECT r = rects[n];
            const int cx = round_px(r.left + content_.panels[n].x.fraction(x) * (r.right - r.left));
            line(dc, cx, r.top, cx, r.bottom);
        }
    }
    if (focused_) {
        RECT focus = all;
        InflateRect(&focus, -2, -2);
        DrawFocusRect(dc, &focus);
    }
}

LRESULT ResponsePlot::handle(UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        const HDC dc = BeginPaint(hwnd_, &ps);
        RECT all;
        GetClientRect(hwnd_, &all);
        // Drawn off screen, then copied, so a redraw does not flicker.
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
    case WM_PRINTCLIENT: { // A picture of the window (WM_PRINT).
        RECT all;
        GetClientRect(hwnd_, &all);
        paint(reinterpret_cast<HDC>(w), all);
        return 0;
    }
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    case WM_SETFOCUS:
        focused_ = true;
        changed();
        return 0;
    case WM_KILLFOCUS:
        focused_ = false;
        changed();
        return 0;
    case WM_LBUTTONDOWN:
    case WM_MOUSEMOVE: {
        if (message == WM_MOUSEMOVE && !(w & MK_LBUTTON))
            break;
        if (message == WM_LBUTTONDOWN && !content_.panels.empty()) {
            SetFocus(hwnd_);
            if (!hwnd_)
                return 0;
            SetCapture(hwnd_); // The drag follows the pointer past the plot's edge.
        }
        const bool dragging = message == WM_MOUSEMOVE && GetCapture() == hwnd_;
        struct DcGuard {
            HWND window;
            HDC dc;
            ~DcGuard() {
                if (dc)
                    ReleaseDC(window, dc);
            }
        } dc_guard{hwnd_, GetDC(hwnd_)};
        std::vector<RECT> rects;
        if (dc_guard.dc) {
            std::optional<Selected> font;
            if (font_)
                font.emplace(dc_guard.dc, font_);
            RECT all;
            GetClientRect(hwnd_, &all);
            rects = panel_rects(dc_guard.dc, all);
        }
        const POINT at{static_cast<short>(LOWORD(l)), static_cast<short>(HIWORD(l))};
        // While dragging, the panel nearest the pointer, wherever it is.
        std::size_t nearest = 0;
        const auto off = [&](const RECT& r) {
            return std::max({r.top - at.y, at.y - r.bottom, 0L}) +
                   std::max({r.left - at.x, at.x - r.right, 0L});
        };
        for (std::size_t n = 1; n < rects.size(); ++n)
            if (off(rects[n]) < off(rects[nearest]))
                nearest = n;
        for (std::size_t n = 0; n < rects.size(); ++n) {
            RECT r = rects[n];
            InflateRect(&r, 4, 4);
            if (!PtInRect(&r, at) && !(dragging && n == nearest))
                continue;
            const auto& p = content_.panels[n];
            const double width = std::max<double>(rects[n].right - rects[n].left, 1);
            const double height = std::max<double>(rects[n].bottom - rects[n].top, 1);
            const double fx = std::clamp((at.x - rects[n].left) / width, 0.0, 1.0);
            const double fy = std::clamp((rects[n].bottom - at.y) / height, 0.0, 1.0);
            const double x = p.x.value_at(fx);
            if (message == WM_LBUTTONDOWN && hooks_.selected)
                if (const auto output = curve_at(p, x, fy, 6 * scale_ / height))
                    hooks_.selected(*output);
            if (cursor_shown())
                move_cursor(x);
            break;
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd_)
            ReleaseCapture();
        return 0;
    case WM_KEYDOWN: {
        std::optional<CursorKey> key;
        switch (w) {
        case VK_LEFT:
            key = CursorKey::left;
            break;
        case VK_RIGHT:
            key = CursorKey::right;
            break;
        case VK_HOME:
            key = CursorKey::home;
            break;
        case VK_END:
            key = CursorKey::end;
            break;
        default:
            break;
        }
        if (!key || content_.panels.empty())
            break;
        move_cursor(cursor_key(content_, cursor(), *key, GetKeyState(VK_SHIFT) < 0));
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(hwnd_, message, w, l);
}
} // namespace convolver::vst3::win
