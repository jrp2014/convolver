// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// PLUG-105: what Convolver's Windows window (editor_win.cpp) asks of the
// Windows shell: Choose File…'s dialog, the clipboard, File Explorer and
// files dropped on the window. Apart from the window so that only this
// file needs the shell's COM interfaces.
#include <filesystem>
#include <string>
#include <windows.h>

#include <shellapi.h> // HDROP

struct IFileDialog;

namespace convolver::vst3::win {
// Choose File…'s dialog: the system's file dialog, owned by the host's
// window. Its show() runs a modal loop, in which the host may remove the
// view and close() the dialog, or Choose File… may open another.
class FileDialog {
  public:
    FileDialog() = default;
    ~FileDialog() {
        close();
    }
    FileDialog(const FileDialog&) = delete;
    FileDialog& operator=(const FileDialog&) = delete;

    struct Chosen {
        bool opened = false;   // False: the dialog could not be made (`result` says why).
        HRESULT result = S_OK; // ERROR_CANCELLED's when the user or close() cancelled it.
        std::wstring path;     // The file chosen; empty when none was.
    };
    // Shows the dialog over `owner`'s top-level window, with `title` and
    // its OK button's `ok_label`, until a file is chosen or it is closed.
    Chosen show(HWND owner, const std::wstring& title, const std::wstring& ok_label);
    // Cancels the dialog that is open, if any.
    void close();

  private:
    IFileDialog* dialog_ = nullptr; // While it is open.
};

// Puts `text` on the clipboard, owned by `owner`; false when it could not.
bool copy_text(HWND owner, const std::wstring& text);
// Selects `file` in File Explorer, or opens its folder when the file is not
// there yet; false when neither could be done.
bool show_in_explorer(HWND owner, const std::filesystem::path& file);
// The first file of a drop, which this releases; empty for none.
std::wstring dropped_file(HDROP drop);
} // namespace convolver::vst3::win
