// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// PLUG-105: what Convolver's Windows window (editor_win.cpp) tells screen
// readers beyond its controls' own text, through IAccPropServices (MSAA,
// which UI Automation bridges for Narrator and NVDA): names, descriptions,
// values and announcements. Apart from the window so that only this file
// needs oleacc and UI Automation and owns the COM service's lifetime.
#include "editor_win_resources.hpp"
#include <optional>
#include <string>
#include <vector>
#include <windows.h>

struct IAccPropServices;

namespace convolver::vst3::win {
// One window's annotations, from attachment until the window closes. The
// host's UI thread only.
class ScreenReaders {
  public:
    ScreenReaders() = default;
    ~ScreenReaders() {
        stop();
    }
    ScreenReaders(const ScreenReaders&) = delete;
    ScreenReaders& operator=(const ScreenReaders&) = delete;

    // As the window is attached: COM on this thread, for the service.
    void start();
    // As its controls go: clears what was given to each control named,
    // described or announced, and releases the service.
    void stop();
    // The name Narrator and NVDA read for a control whose own text is not
    // its name (a trackbar, a box, a list).
    void name(HWND control, const std::wstring& words);
    // DIAG-30: what a control does, read after its name, where a tooltip
    // alone says it (Bypass, whose help changes with what bypass plays).
    void describe(HWND control, const std::wstring& words);
    // VST3-33: the value read for a trackbar, `text` in place of its
    // position, or its own again when empty; screen readers are told it
    // changed. False when it could not be set.
    bool value(HWND control, const std::wstring& text);
    // PLUG-102: `control`'s text read at once, as VoiceOver does an
    // announcement: a UI Automation live region, assertive.
    void announce(HWND control);
    // EDGE-2 step 7: a control's role, where its window class gives none
    // (the Response plot is a chart).
    void role(HWND control, long role);

  private:
    IAccPropServices* service();
    void remember(HWND control);

    std::optional<resources::Com> com_;
    IAccPropServices* service_ = nullptr;
    std::vector<HWND> named_; // Controls given a property, cleared on stop().
};
} // namespace convolver::vst3::win
