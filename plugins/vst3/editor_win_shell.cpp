// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-105: the Windows shell for Convolver's Windows window
// (editor_win_shell.hpp).
#include "editor_win_target.hpp"

#include "editor_win_shell.hpp"

#include "editor_win_resources.hpp"

#include <shlobj.h>
#include <shobjidl.h>

#include <cstddef>
#include <cstring>
#include <cwchar>
#include <initializer_list>
#include <iterator>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _MSC_VER
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#endif

namespace convolver::vst3::win {

FileDialog::Chosen FileDialog::show(HWND owner, const std::wstring& title,
                                    const std::wstring& ok_label) {
    Chosen chosen;
    resources::Com com;
    IFileOpenDialog* dialog = nullptr;
    chosen.result = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                     IID_IFileOpenDialog, reinterpret_cast<void**>(&dialog));
    if (FAILED(chosen.result))
        return chosen;
    chosen.opened = true;
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST |
                       FOS_ALLOWMULTISELECT);
    // DIAG-30: the title bar cut the whole prompt short, so it holds a short
    // title, and the file name box says which files will do.
    // A list can have any extension. Keep all files available by default.
    constexpr COMDLG_FILTERSPEC types[] = {
        {L"All files", L"*.*"},
        {L"Configurations and lists", L"*.cfg;*.txt"},
        {L"Impulse responses", L"*.wav;*.wave;*.aif;*.aiff;*.caf;*.w64;*.rf64"},
        {L"Convolver presets", L"*.vstpreset"}};
    dialog->SetFileTypes(static_cast<UINT>(std::size(types)), types);
    dialog->SetTitle(title.c_str());
    dialog->SetFileNameLabel(L"IR file, .cfg, list or .vstpreset:");
    dialog->SetOkButtonLabel(ok_label.c_str());
    run(*dialog, owner, chosen);
    return chosen;
}

FileDialog::Chosen FileDialog::folder(HWND owner, const std::wstring& title,
                                      const std::wstring& ok_label) {
    Chosen chosen;
    resources::Com com;
    IFileOpenDialog* dialog = nullptr;
    chosen.result = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                     IID_IFileOpenDialog, reinterpret_cast<void**>(&dialog));
    if (FAILED(chosen.result))
        return chosen;
    chosen.opened = true;
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_PICKFOLDERS);
    dialog->SetTitle(title.c_str());
    dialog->SetOkButtonLabel(ok_label.c_str());
    run(*dialog, owner, chosen);
    return chosen;
}

FileDialog::Chosen FileDialog::save(HWND owner, const std::wstring& title,
                                    const std::wstring& ok_label, const std::filesystem::path& to) {
    Chosen chosen;
    resources::Com com;
    IFileSaveDialog* dialog = nullptr;
    chosen.result = CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER,
                                     IID_IFileSaveDialog, reinterpret_cast<void**>(&dialog));
    if (FAILED(chosen.result))
        return chosen;
    chosen.opened = true;
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    // It never offers to replace a file: the caller refuses one that exists.
    dialog->SetOptions((options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST) &
                       ~static_cast<FILEOPENDIALOGOPTIONS>(FOS_OVERWRITEPROMPT));
    constexpr COMDLG_FILTERSPEC types[] = {{L"Configurations", L"*.cfg"}};
    dialog->SetFileTypes(static_cast<UINT>(std::size(types)), types);
    dialog->SetDefaultExtension(L"cfg");
    dialog->SetTitle(title.c_str());
    dialog->SetOkButtonLabel(ok_label.c_str());
    dialog->SetFileName(to.filename().c_str());
    IShellItem* folder = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(to.parent_path().c_str(), nullptr, IID_IShellItem,
                                              reinterpret_cast<void**>(&folder)))) {
        dialog->SetFolder(folder);
        folder->Release();
    }
    run(*dialog, owner, chosen);
    return chosen;
}

// Shows the dialog, puts what was chosen in `chosen` and releases it.
void FileDialog::run(IFileDialog& dialog, HWND owner, Chosen& chosen) {
    struct Release {
        IUnknown* object = nullptr;
        ~Release() {
            if (object)
                object->Release();
        }
    };
    struct DialogGuard {
        IFileDialog*& slot;
        IFileDialog& dialog;
        ~DialogGuard() {
            // A dialog opened meanwhile, after close(), is that one's.
            if (slot == &dialog)
                slot = nullptr;
            dialog.Release();
        }
    } guard{dialog_, dialog};
    dialog_ = &dialog;
    chosen.result = dialog.Show(GetAncestor(owner, GA_ROOT));
    const auto take = [&](IShellItem* item) {
        Release hold{item};
        PWSTR path = nullptr;
        chosen.result = item->GetDisplayName(SIGDN_FILESYSPATH, &path);
        if (SUCCEEDED(chosen.result) && path) {
            struct Free {
                PWSTR text;
                ~Free() {
                    CoTaskMemFree(text);
                }
            } free_path{path};
            chosen.paths.emplace_back(path);
        }
    };
    IFileOpenDialog* open = nullptr;
    if (SUCCEEDED(chosen.result) &&
        SUCCEEDED(dialog.QueryInterface(IID_IFileOpenDialog, reinterpret_cast<void**>(&open)))) {
        Release hold_open{open};
        IShellItemArray* items = nullptr;
        chosen.result = open->GetResults(&items);
        if (SUCCEEDED(chosen.result) && items) {
            Release hold_items{items};
            DWORD count = 0;
            items->GetCount(&count);
            for (DWORD i = 0; i < count && SUCCEEDED(chosen.result); ++i) {
                IShellItem* item = nullptr;
                chosen.result = items->GetItemAt(i, &item);
                if (SUCCEEDED(chosen.result) && item)
                    take(item);
            }
        }
        // Some of them alone would be another choice.
        if (FAILED(chosen.result))
            chosen.paths.clear();
    } else if (SUCCEEDED(chosen.result)) {
        IShellItem* item = nullptr;
        chosen.result = dialog.GetResult(&item);
        if (SUCCEEDED(chosen.result) && item)
            take(item);
    }
}

void FileDialog::close() {
    if (IFileDialog* dialog = dialog_) {
        dialog_ = nullptr;
        // Its Cancel button: Close(), called while the dialog's loop ran a
        // timer, left it on the screen (Windows Server 2025; not in Wine).
        HWND window = nullptr;
        IOleWindow* shown = nullptr;
        if (SUCCEEDED(dialog->QueryInterface(IID_IOleWindow, reinterpret_cast<void**>(&shown)))) {
            shown->GetWindow(&window);
            shown->Release();
        }
        if (!window || !PostMessageW(window, WM_COMMAND, IDCANCEL, 0))
            dialog->Close(HRESULT_FROM_WIN32(ERROR_CANCELLED));
    }
}

namespace {
// The text dialog's template, in dialog units: its controls, described as the
// resource compiler would.
class Template {
  public:
    Template(short wide, short high) {
        DLGTEMPLATE head{};
        head.style = DS_SETFONT | DS_MODALFRAME | DS_FIXEDSYS | DS_CENTER | WS_POPUP | WS_CAPTION |
                     WS_SYSMENU;
        head.cx = wide;
        head.cy = high;
        add(&head, sizeof head);
        words({0, 0, 0}); // No menu, the dialog's own class, no title yet.
        words({9});
        text(L"Segoe UI");
    }
    // `type`: 0x80 a button, 0x81 an edit box, 0x82 a label.
    void control(WORD type, WORD id, DWORD style, short x, short y, short wide, short high) {
        bytes_.resize((bytes_.size() + 3) / 4 * 4);
        DLGITEMTEMPLATE item{};
        item.style = WS_CHILD | WS_VISIBLE | style;
        item.x = x;
        item.y = y;
        item.cx = wide;
        item.cy = high;
        item.id = id;
        add(&item, sizeof item);
        words({0xFFFF, type, 0, 0}); // No text yet, no more data.
        ++controls_;
    }
    const DLGTEMPLATE* get() {
        std::memcpy(bytes_.data() + offsetof(DLGTEMPLATE, cdit), &controls_, sizeof controls_);
        return reinterpret_cast<const DLGTEMPLATE*>(bytes_.data());
    }

  private:
    void add(const void* from, std::size_t size) {
        const auto* bytes = static_cast<const BYTE*>(from);
        bytes_.insert(bytes_.end(), bytes, bytes + size);
    }
    void words(std::initializer_list<WORD> values) {
        for (const WORD value : values)
            add(&value, sizeof value);
    }
    void text(const wchar_t* value) {
        add(value, (std::wcslen(value) + 1) * sizeof(wchar_t));
    }
    std::vector<BYTE> bytes_;
    WORD controls_ = 0;
};
enum TextDialogPart : WORD { question = 10, box, help };
} // namespace

INT_PTR CALLBACK TextDialog::proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    try {
        if (message == WM_INITDIALOG) {
            SetWindowLongPtrW(window, DWLP_USER, l);
            auto* dialog = reinterpret_cast<TextDialog*>(l);
            if (!dialog || !dialog->words_) {
                EndDialog(window, IDCANCEL);
                return TRUE;
            }
            dialog->window_ = window;
            const Words& words = *dialog->words_;
            SetWindowTextW(window, words.title.c_str());
            SetDlgItemTextW(window, question, words.question.c_str());
            SetDlgItemTextW(window, box, words.text.c_str());
            SetDlgItemTextW(window, help, words.help.c_str());
            SetDlgItemTextW(window, IDOK, words.button.c_str());
            SetDlgItemTextW(window, IDCANCEL, L"Cancel");
            SendDlgItemMessageW(window, box, EM_SETSEL, 0, -1);
            return TRUE; // The focus to the first control that takes it, the box.
        }
        if (message != WM_COMMAND || (LOWORD(w) != IDOK && LOWORD(w) != IDCANCEL))
            return FALSE;
        if (LOWORD(w) == IDOK) {
            auto* dialog = reinterpret_cast<TextDialog*>(GetWindowLongPtrW(window, DWLP_USER));
            if (dialog) {
                const HWND edit = GetDlgItem(window, box);
                std::wstring typed(static_cast<std::size_t>(GetWindowTextLengthW(edit)) + 1, L'\0');
                typed.resize(static_cast<std::size_t>(
                    GetWindowTextW(edit, typed.data(), static_cast<int>(typed.size()))));
                dialog->typed_ = std::move(typed);
            }
        }
        EndDialog(window, LOWORD(w));
        return TRUE;
    } catch (...) {
        EndDialog(window, IDCANCEL);
        return TRUE;
    }
}

TextDialog::Answer TextDialog::show(HWND owner, const Words& words) {
    if (words_)
        return {.opened = true, .text = {}}; // One at a time.
    Template made(220, 74);
    made.control(0x82, question, SS_LEFT | SS_NOPREFIX, 7, 7, 206, 9);
    made.control(0x81, box, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 7, 19, 206, 13);
    made.control(0x82, help, SS_LEFT | SS_NOPREFIX, 7, 35, 206, 9);
    made.control(0x80, IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, 109, 53, 50, 14);
    made.control(0x80, IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 163, 53, 50, 14);
    words_ = &words;
    const INT_PTR chosen =
        DialogBoxIndirectParamW(resources::own_module(), made.get(), GetAncestor(owner, GA_ROOT),
                                &TextDialog::proc, reinterpret_cast<LPARAM>(this));
    window_ = nullptr;
    words_ = nullptr;
    Answer answer;
    answer.opened = chosen > 0;
    if (chosen == IDOK)
        answer.text = std::exchange(typed_, {});
    return answer;
}

void TextDialog::close() {
    if (window_)
        PostMessageW(window_, WM_COMMAND, IDCANCEL, 0);
}

bool copy_text(HWND owner, const std::wstring& text) {
    bool success = false;
    // Another program, such as a clipboard history, may hold the clipboard
    // for a moment: tried for a quarter of a second.
    const auto open = [&] {
        for (int i = 0; i < 10; ++i) {
            if (OpenClipboard(owner))
                return true;
            Sleep(25);
        }
        return OpenClipboard(owner) != FALSE;
    };
    if (!text.empty() && open()) {
        const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
            if (void* to = GlobalLock(memory)) {
                std::memcpy(to, text.c_str(), bytes);
                GlobalUnlock(memory);
                success = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory);
            }
            if (!success)
                GlobalFree(memory);
        }
        CloseClipboard();
    }
    return success;
}

bool show_in_explorer(HWND owner, const std::filesystem::path& file) {
    std::error_code error;
    resources::Com com;
    if (std::filesystem::exists(file, error)) {
        if (PIDLIST_ABSOLUTE item = ILCreateFromPathW(file.c_str())) {
            const HRESULT shown = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
            ILFree(item);
            if (SUCCEEDED(shown))
                return true;
        }
    }
    const auto folder = file.parent_path();
    return reinterpret_cast<INT_PTR>(
               ShellExecuteW(owner, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

std::vector<std::wstring> dropped_files(HDROP drop) {
    std::vector<std::wstring> paths;
    const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
    for (UINT i = 0; i < count; ++i) {
        const UINT n = DragQueryFileW(drop, i, nullptr, 0);
        std::wstring path(static_cast<std::size_t>(n) + 1, L'\0');
        path.resize(DragQueryFileW(drop, i, path.data(), n + 1));
        if (!path.empty())
            paths.push_back(std::move(path));
    }
    DragFinish(drop);
    return paths;
}
} // namespace convolver::vst3::win
