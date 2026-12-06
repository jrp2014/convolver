// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>
#include <windows.h>

namespace {
#include "blend.inc"
#include "pen.inc"
enum class StatusSymbol { active, failed, waiting, fault, bypassed, empty };
struct Content {
    StatusSymbol symbol = StatusSymbol::active;
    bool box = false;
    bool boxed() const {
        return box;
    }
    StatusSymbol message_tone() const {
        return symbol;
    }
};
constexpr double margin = 20, inner = 520;
struct Fixture {
    StatusPen status_pen_;
    Content content_;
    bool contrast_ = false, status_coloured_ = false, alternative = false;
    COLORREF grey_{}, status_colour_{};
    HBRUSH tint_ = nullptr;
    RECT dot_{}, box_{};
    std::array<int, 3> separators_{};
    double scale = 1;
    int px(double value) {
        return static_cast<int>(std::lround(value * scale));
    }
    COLORREF system_colour(int index) {
        if (!alternative)
            return ::GetSysColor(index);
        switch (index) {
        case COLOR_WINDOW:
            return RGB(5, 12, 21);
        case COLOR_WINDOWTEXT:
            return RGB(245, 232, 155);
        case COLOR_3DSHADOW:
            return RGB(110, 120, 140);
        default:
            return RGB(160, 173, 188);
        }
    }
    COLORREF tone_colour(StatusSymbol status) {
        switch (status) {
        case StatusSymbol::active:
            return RGB(16, 124, 16);
        case StatusSymbol::failed:
            return RGB(196, 43, 28);
        case StatusSymbol::fault:
            return RGB(157, 93, 0);
        default:
            return grey_;
        }
    }
    ~Fixture() {
        if (tint_)
            DeleteObject(tint_);
    }
    void settings(StatusSymbol status, bool boxed, int dpi, bool high, bool alt) {
        scale = dpi / 96.;
        contrast_ = high;
        alternative = alt;
        grey_ = system_colour(COLOR_GRAYTEXT);
        content_ = {status, boxed};
        status_colour_ = tone_colour(status);
        status_coloured_ = status_colour_ != grey_;
        if (tint_)
            DeleteObject(tint_);
        tint_ = CreateSolidBrush(blend(status_colour_, system_colour(COLOR_WINDOW), 0.08));
        dot_ = {px(13), px(12), px(23), px(22)};
        box_ = {px(20), px(44), px(540), px(100)};
        separators_ = {px(32), px(120), px(145)};
    }
#define GetSysColor(index) system_colour(index)
    void before(HDC dc) {
#include "before.inc"
    }
    void after(HDC dc) {
#include "after.inc"
    }
#undef GetSysColor
};
constexpr int width = 1100, height = 330;
struct Surface {
    HDC dc = CreateCompatibleDC(nullptr);
    void* pixels = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ original = nullptr;
    Surface() {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (!dc || !bitmap)
            throw std::runtime_error("DIB creation failed");
        original = SelectObject(dc, bitmap);
    }
    ~Surface() {
        SelectObject(dc, original);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
    void clear() {
        std::memset(pixels, 0x71, width * height * 4);
    }
};
void check_pixels(Fixture& f) {
    Surface a, b;
    int cases = 0;
    for (int dpi : {96, 120, 144, 192})
        for (bool high : {false, true})
            for (bool alt : {false, true})
                for (auto status :
                     {StatusSymbol::active, StatusSymbol::failed, StatusSymbol::waiting,
                      StatusSymbol::fault, StatusSymbol::bypassed, StatusSymbol::empty})
                    for (bool boxed : {false, true}) {
                        f.settings(status, boxed, dpi, high, alt);
                        for (int empty = 0; empty < 4; ++empty) {
                            auto dot = f.dot_, box = f.box_;
                            if (empty & 1)
                                SetRectEmpty(&f.dot_);
                            if (empty & 2)
                                SetRectEmpty(&f.box_);
                            a.clear();
                            b.clear();
                            const auto before_pen = GetCurrentObject(b.dc, OBJ_PEN),
                                       before_brush = GetCurrentObject(b.dc, OBJ_BRUSH);
                            const auto pen_colour = SetDCPenColor(b.dc, RGB(13, 29, 47));
                            const auto brush_colour = SetDCBrushColor(b.dc, RGB(82, 63, 29));
                            f.before(a.dc);
                            f.after(b.dc);
                            GdiFlush();
                            if (std::memcmp(a.pixels, b.pixels, width * height * 4) != 0) {
                                std::printf("DIB mismatch dpi=%d contrast=%d palette=%d status=%d "
                                            "boxed=%d empty=%d\n",
                                            dpi, high, alt, static_cast<int>(status), boxed, empty);
                                throw std::runtime_error("different pixels");
                            }
                            if (GetCurrentObject(b.dc, OBJ_PEN) != before_pen ||
                                GetCurrentObject(b.dc, OBJ_BRUSH) != before_brush ||
                                GetDCPenColor(b.dc) != RGB(13, 29, 47) ||
                                GetDCBrushColor(b.dc) != RGB(82, 63, 29))
                                throw std::runtime_error("drawing context changed");
                            SetDCPenColor(b.dc, pen_colour);
                            SetDCBrushColor(b.dc, brush_colour);
                            f.dot_ = dot;
                            f.box_ = box;
                            ++cases;
                        }
                    }
    std::printf("Compared all pixels and DC state in %d cases\n", cases);
}
struct Window {
    Fixture& fixture;
    bool after = false;
    int paints = 0;
    HWND hwnd = nullptr;
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCCREATE)
            SetWindowLongPtrW(
                h, GWLP_USERDATA,
                reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (m != WM_PAINT || !self)
            return DefWindowProcW(h, m, w, l);
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(h, &ps);
        if (self->after)
            self->fixture.after(dc);
        else
            self->fixture.before(dc);
        EndPaint(h, &ps);
        ++self->paints;
        return 0;
    }
    Window(Fixture& f) : fixture(f) {
        WNDCLASSW cls{};
        cls.lpfnWndProc = proc;
        cls.lpszClassName = L"ConvolverGdiTrial";
        cls.hInstance = GetModuleHandleW(nullptr);
        if (!RegisterClassW(&cls))
            throw std::runtime_error("register class");
        hwnd = CreateWindowExW(0, cls.lpszClassName, L"Trial", WS_POPUP, 0, 0, 600, 190, nullptr,
                               nullptr, cls.hInstance, this);
        if (!hwnd)
            throw std::runtime_error("create window");
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd);
    }
    ~Window() {
        DestroyWindow(hwnd);
        UnregisterClassW(L"ConvolverGdiTrial", GetModuleHandleW(nullptr));
    }
    double timed(bool candidate, int count) {
        after = candidate;
        auto start = std::chrono::steady_clock::now();
        int initial = paints;
        for (int i = 0; i < count; ++i) {
            InvalidateRect(hwnd, nullptr, FALSE);
            UpdateWindow(hwnd);
        }
        GdiFlush();
        if (paints - initial != count)
            throw std::runtime_error("paint dispatch incomplete");
        return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                   .count() /
               count;
    }
};
void compare(Fixture& f, Window& w, StatusSymbol symbol, bool boxed, int dpi, bool high) {
    f.settings(symbol, boxed, dpi, high, false);
    w.timed(false, 400);
    w.timed(true, 400);
    std::array<double, 9> baseline{}, candidate{}, paired{};
    for (int i = 0; i < 9; ++i) {
        if (i % 2 == 0) {
            baseline[i] = w.timed(false, 2000);
            candidate[i] = w.timed(true, 2000);
        } else {
            candidate[i] = w.timed(true, 2000);
            baseline[i] = w.timed(false, 2000);
        }
        paired[i] = 100 * (1 - candidate[i] / baseline[i]);
        std::printf("sample status=%d dpi=%d round=%d old=%.3f new=%.3f us\n", int(symbol), dpi, i,
                    baseline[i], candidate[i]);
    }
    std::sort(baseline.begin(), baseline.end());
    std::sort(candidate.begin(), candidate.end());
    std::sort(paired.begin(), paired.end());
    std::printf("SUMMARY status=%d boxed=%d dpi=%d high_contrast=%d median_us=%.3f -> %.3f "
                "paired_median=%.2f%% range=%.2f%%..%.2f%%\n",
                int(symbol), boxed, dpi, high, baseline[4], candidate[4], paired[4], paired.front(),
                paired.back());
}
} // namespace
int main() try {
    SetProcessDPIAware();
    // Warm GDI and window class services before the handle balance check.
    {
        Fixture f;
        f.settings(StatusSymbol::empty, false, 96, false, false);
        Window w(f);
        w.timed(false, 2);
    }
    const auto before = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    {
        Fixture f;
        check_pixels(f);
        Window w(f);
        compare(f, w, StatusSymbol::active, false, 96, false);
        compare(f, w, StatusSymbol::waiting, false, 144, false);
        compare(f, w, StatusSymbol::failed, true, 96, false);
        compare(f, w, StatusSymbol::fault, true, 144, true);
    }
    GdiFlush();
    const auto after = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    std::printf("GDI handles before=%lu after=%lu\n", before, after);
    return before == after ? 0 : 1;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
