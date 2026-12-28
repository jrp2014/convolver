// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// PLUG-105: what Convolver's Windows window (editor_win.cpp) asks of the
// Windows shell: Choose File…'s dialog, the clipboard, File Explorer and
// files dropped on the window. Apart from the window so that only this
// file needs the shell's COM interfaces.
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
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
        bool opened = false;             // False: the dialog could not be made (`result` says why).
        HRESULT result = S_OK;           // ERROR_CANCELLED's when the user or close() cancelled it.
        std::vector<std::wstring> paths; // The files chosen; none when none was.
    };
    // Shows the dialog over `owner`'s top-level window, with `title` and
    // its OK button's `ok_label`, until files are chosen (EDGE-19: more than
    // one can be) or it is closed.
    Chosen show(HWND owner, const std::wstring& title, const std::wstring& ok_label);
    // The same for a folder (EDGE-19).
    Chosen folder(HWND owner, const std::wstring& title, const std::wstring& ok_label);
    // The same for a new .cfg, offered as `to`.
    Chosen save(HWND owner, const std::wstring& title, const std::wstring& ok_label,
                const std::filesystem::path& to);
    // Cancels the dialog that is open, if any.
    void close();

  private:
    void run(IFileDialog& dialog, HWND owner, Chosen& chosen);
    IFileDialog* dialog_ = nullptr; // While it is open.
};

// EDGE-4: a small dialog that asks for one line of text. Its show() runs a
// modal loop as FileDialog's does.
class TextDialog {
  public:
    TextDialog() = default;
    ~TextDialog() {
        close();
    }
    TextDialog(const TextDialog&) = delete;
    TextDialog& operator=(const TextDialog&) = delete;

    struct Words {
        std::wstring title;    // The title bar's.
        std::wstring question; // Over the box.
        std::wstring help;     // Under it.
        std::wstring button;   // Return's.
        std::wstring text;     // In the box at first, selected.
    };
    struct Answer {
        bool opened = false;              // False: the dialog could not be made.
        std::optional<std::wstring> text; // None when it was cancelled.
    };
    Answer show(HWND owner, const Words& words);
    // Cancels the dialog that is open, if any.
    void close();
    // The dialog while it is open, for the tests.
    HWND window() const noexcept {
        return window_;
    }

  private:
    static INT_PTR CALLBACK proc(HWND window, UINT message, WPARAM w, LPARAM l);
    HWND window_ = nullptr;
    const Words* words_ = nullptr;
    std::wstring typed_;
};

// Puts `text` on the clipboard, owned by `owner`; false when it could not.
bool copy_text(HWND owner, const std::wstring& text);
// Selects `file` in File Explorer, or opens its folder when the file is not
// there yet; false when neither could be done.
bool show_in_explorer(HWND owner, const std::filesystem::path& file);
// The files and folders of a drop, which this releases.
std::vector<std::wstring> dropped_files(HDROP drop);
} // namespace convolver::vst3::win
