// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// PLUG-105: what Convolver's Windows window (editor_win.cpp) tells screen
// readers beyond its controls' own text, through IAccPropServices (MSAA,
// which UI Automation bridges for Narrator and NVDA): names, descriptions,
// values and announcements. VST3-33, VST3-48: where that bridge loses
// what was given (a trackbar's value, an announcement), UI Automation is
// told directly. Apart from the window so that only this file needs oleacc
// and UI Automation and owns the COM service's lifetime.
#include "editor_win_resources.hpp"
#include <optional>
#include <string>
#include <vector>
#include <windows.h>

struct IAccPropServices;
struct IRawElementProviderSimple;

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

    // As the window is attached: COM on this thread, for the service, and
    // the window that holds the controls.
    void start(HWND window);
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
    // VST3-33: the trackbar `control`, named `words`, as UI Automation gives
    // it to Narrator: a slider whose value is the one value() gives. A
    // trackbar's own element gives only its position, which Narrator reads
    // as a percentage of its travel, and takes no value given through MSAA.
    void slider(HWND control, const std::wstring& words);
    // PLUG-111: the push button `control`, named `words`, as a button that
    // drops a menu, open or closed (menu_open()): what its text shows (an
    // arrow) is not its name.
    void menu_button(HWND control, const std::wstring& words);
    void menu_open(HWND control, bool open);
    // VST3-53: any menu of the window's has closed. Screen readers are told
    // that the focus is back on a control with its own element, which
    // Windows says only for its own controls: Narrator otherwise stays at
    // the item chosen. It still drops what is announced in the second or so
    // after a menu, such as Copy Data's answer: its limitation (PLUG-111).
    void menu_closed();
    // PLUG-102: `words` read at once, as VoiceOver does an announcement.
    // VST3-48: a UI Automation notification, which Narrator says whatever
    // has the focus; where Windows has none (before Windows 10 1709),
    // `control` becomes an assertive live region, its text read.
    // `whole`: said in full even if another announcement follows at once
    // (a refusal), where otherwise the latest replaces it (a cursor's line).
    void announce(HWND control, const std::wstring& words, bool whole = false);
    // EDGE-2 step 7: a control's role, where its window class gives none
    // (the Response plot is a chart).
    void role(HWND control, long role);

  private:
    IAccPropServices* service();
    void remember(HWND control);
    void name_element(HWND control, const std::wstring& words, bool menu);
    // The UI Automation element of a slider or menu button, or null.
    IRawElementProviderSimple* element(HWND control) const;

    std::optional<resources::Com> com_;
    IAccPropServices* service_ = nullptr;
    std::vector<HWND> named_; // Controls given a property, cleared on stop().
    HWND window_ = nullptr;
    // Each control with its own element, and the element announcements come
    // from (a window of one pixel, made when first needed), each released
    // on stop().
    std::vector<std::pair<HWND, IRawElementProviderSimple*>> elements_;
    HWND announcer_ = nullptr;
    IRawElementProviderSimple* announcing_ = nullptr;
};
} // namespace convolver::vst3::win
