// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-2 step 7: the Response workspace's plot in Convolver's Windows window
// (editor_win.cpp), drawn with GDI from the shared model
// (portable/response_view.hpp), as the macOS window draws it with AppKit,
// with the same geometry: every panel with its grid,
// axes, curves in their colours and line patterns with a label at each
// end, landmarks and the cursor, or the message in its place. A focusable
// control: clicking a curve selects its speaker, and the arrow keys, Home
// and End move the cursor (plot_help). UI Automation has no chart pattern,
// so the window names it with its view and pair and gives the summary and
// the cursor line as its value (the plan's Accessibility).
#include "response_view.hpp"
#include <functional>
#include <limits>
#include <vector>
#include <windows.h>

namespace convolver::vst3::win {
class ResponsePlot {
  public:
    struct Hooks {
        std::function<void(std::size_t)> selected; // A click on a speaker's curve.
        std::function<void()> cursor_changed;      // Moved, shown or hidden.
    };
    ResponsePlot() = default;
    ~ResponsePlot();
    ResponsePlot(const ResponsePlot&) = delete;
    ResponsePlot& operator=(const ResponsePlot&) = delete;

    // The window class, registered by the first window and removed by the last.
    static void register_class(HMODULE module);
    static void unregister_class(HMODULE module);
    // Takes over `window`, a child of plot_class made by the editor (so it
    // has the editor's keyboard handling); `font` for its figures, `scale`
    // the window's pixels per 1/96 inch.
    void attach(HWND window, Hooks hooks);
    void detach();
    void set_style(HFONT font, double scale, bool contrast);
    void show(const view::ResponseContent& content);
    // Show Cursor; the cursor also shows while the plot has the focus.
    void set_cursor_wanted(bool wanted);
    bool cursor_shown() const;
    // Where the cursor is, on a point of the selected speaker's curve.
    double cursor() const;
    HWND hwnd() const {
        return hwnd_;
    }
    bool focused() const {
        return focused_;
    }
    // A curve's colour, and its swatch in the legend: a short line in its
    // colour and pattern.
    COLORREF colour(view::CurveColour which, std::size_t shade) const;
    void draw_swatch(HDC dc, const RECT& r, view::CurveColour which, view::LineDash dash,
                     std::size_t shade = 0) const;

  private:
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT, WPARAM, LPARAM);
    void paint(HDC dc, const RECT& all) const;
    std::vector<RECT> panel_rects(HDC dc, const RECT& all) const;
    int text_width(HDC dc, const std::wstring& text) const;
    void move_cursor(double x);
    void changed();

    HWND hwnd_ = nullptr;
    Hooks hooks_;
    HFONT font_ = nullptr;
    double scale_ = 1;
    bool contrast_ = false;
    view::ResponseContent content_;
    bool wanted_ = false;
    bool focused_ = false;
    double cursor_x_ = std::numeric_limits<double>::quiet_NaN();
};
} // namespace convolver::vst3::win
