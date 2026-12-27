// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-20: the Speakers workspace's list of outputs in Convolver's Windows
// window (editor_win.cpp), from the shared model (portable/outputs_view.hpp):
// for each output a radio button with its name, which selects it for the
// Adjust box, its Mute and Solo boxes, its level bar and two lines of words.
// The buttons are the system's, so Tab, Space and screen readers work as in
// the rest of the window; the list paints what lies beside them and scrolls
// them. It knows nothing of the plug-in: the window acts on its hooks.
#include "outputs_view.hpp"
#include <cstddef>
#include <functional>
#include <string>
#include <vector>
#include <windows.h>

namespace convolver::vst3::win {
class OutputsList {
  public:
    struct Hooks {
        // Makes a button in the list as the window makes its other controls.
        std::function<HWND(HWND list, const std::wstring& title, DWORD style, int id)> make;
        std::function<void(HWND)> closing; // One of them is about to go.
        // What a button is called, and what a screen reader adds to it.
        std::function<void(HWND, const std::wstring& name, const std::wstring& more)> describe;
        std::function<void(std::size_t output)> select;
        std::function<void(std::size_t output, bool on)> mute, solo;
    };
    OutputsList() = default;
    ~OutputsList();
    OutputsList(const OutputsList&) = delete;
    OutputsList& operator=(const OutputsList&) = delete;

    // The window class, registered by the first window and removed by the last.
    static void register_class(HMODULE module);
    static void unregister_class(HMODULE module);
    // The editor creates this child window and places it.
    void attach(HWND window, Hooks hooks);
    void detach();
    struct Fonts {
        HFONT title = nullptr, box = nullptr, words = nullptr;
    };
    void set_style(const Fonts& fonts, double scale, bool contrast);
    // How tall it is with every row in view, in pixels; 0 without rows.
    int natural_height(std::size_t rows) const;
    void show(const view::OutputsContent& content, std::size_t selected);
    // Scrolls the row that holds `control` into view; nothing for another's.
    void reveal(HWND control);
    // The selected row, chosen elsewhere (Response's legend).
    void reveal_selected();

  private:
    struct Row {
        HWND select = nullptr, mute = nullptr, solo = nullptr;
        std::wstring described;
    };
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT, WPARAM, LPARAM);
    void make_rows(std::size_t count);
    void place(); // The buttons and the scroll bar, for the size and the scroll.
    void scroll_to(int y);
    void reveal_row(std::size_t i);
    void paint(HDC dc, const RECT& all) const;
    void paint_row(HDC dc, const RECT& row, std::size_t i) const;
    COLORREF back(std::size_t i) const;
    void make_brush();
    int px(double units) const;
    int font_line(HFONT font) const;
    int row_height() const;
    std::size_t row_of(HWND control) const; // rows_.size() for none.

    HWND hwnd_ = nullptr;
    Hooks hooks_;
    Fonts fonts_;
    double scale_ = 1;
    bool contrast_ = false;
    view::OutputsContent content_;
    std::size_t selected_ = 0;
    std::vector<Row> rows_;
    int scroll_ = 0;
    HBRUSH chosen_ = nullptr; // Behind the selected row's buttons.
};
} // namespace convolver::vst3::win
