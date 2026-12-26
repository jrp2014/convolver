// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Win32 resources and helpers shared by the editor and its controls.
#include <algorithm>
#include <cmath>
#include <objbase.h>
#include <string>
#include <windows.h>

namespace convolver::vst3::resources {
// This DLL, for its window class, its manifest and its activation context.
inline HMODULE own_module() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&own_module), &module);
    return module;
}

// What every open window shares: the window class and the activation
// context for Common Controls 6, made by the first window and released by
// the last, since a DLL's classes outlive it otherwise.
struct Shared {
    int windows = 0;
    HANDLE context = INVALID_HANDLE_VALUE;
    ATOM window_class = 0;
};
inline Shared& shared() {
    static Shared s;
    return s;
}

// Controls created while this is alive take Common Controls 6's styles.
class Styles {
  public:
    Styles() {
        if (shared().context != INVALID_HANDLE_VALUE)
            active_ = ActivateActCtx(shared().context, &cookie_) != FALSE;
    }
    ~Styles() {
        if (active_)
            DeactivateActCtx(0, cookie_);
    }
    Styles(const Styles&) = delete;
    Styles& operator=(const Styles&) = delete;

  private:
    ULONG_PTR cookie_ = 0;
    bool active_ = false;
};

// COM on this thread for the file dialog, Explorer and the accessible names;
// hosts have usually started it already.
class Com {
  public:
    Com() : started_(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {}
    ~Com() {
        if (started_)
            CoUninitialize();
    }
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;

  private:
    bool started_;
};

// The shared model uses UTF-8 and Win32 takes UTF-16.
inline std::wstring wide(const std::string& text) {
    if (text.empty())
        return {};
    const int n =
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(std::max(n, 0)), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}

inline bool high_contrast() {
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof contrast;
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof contrast, &contrast, 0) &&
           (contrast.dwFlags & HCF_HIGHCONTRASTON);
}

inline COLORREF blend(COLORREF over, COLORREF under, double alpha) {
    const auto mix = [&](int a, int b) {
        return static_cast<BYTE>(std::lround(a * alpha + b * (1 - alpha)));
    };
    return RGB(mix(GetRValue(over), GetRValue(under)), mix(GetGValue(over), GetGValue(under)),
               mix(GetBValue(over), GetBValue(under)));
}

// The status ring can be wider than a stock DC pen. Keep the most recent
// pen for this editor; its key includes both the DPI-scaled width and the
// actual colour, including system colours used in high contrast.
class StatusPen {
  public:
    StatusPen() = default;
    StatusPen(const StatusPen&) = delete;
    StatusPen& operator=(const StatusPen&) = delete;
    ~StatusPen() {
        if (pen_)
            DeleteObject(pen_);
    }
    HPEN get(int width, COLORREF colour) {
        if (!pen_ || width != width_ || colour != colour_) {
            if (pen_)
                DeleteObject(pen_);
            pen_ = CreatePen(PS_SOLID, width, colour);
            width_ = width;
            colour_ = colour;
        }
        return pen_;
    }

  private:
    HPEN pen_ = nullptr;
    int width_ = 0;
    COLORREF colour_ = 0;
};
} // namespace convolver::vst3::resources
