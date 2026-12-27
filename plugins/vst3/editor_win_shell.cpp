// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-105: the Windows shell for Convolver's Windows window
// (editor_win_shell.hpp).
#include "editor_win_target.hpp"

#include "editor_win_shell.hpp"

#include "editor_win_resources.hpp"

#include <shlobj.h>
#include <shobjidl.h>

#include <cstring>
#include <iterator>
#include <system_error>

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
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST);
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
    dialog_ = dialog;
    chosen.result = dialog->Show(GetAncestor(owner, GA_ROOT));
    if (SUCCEEDED(chosen.result)) {
        IShellItem* item = nullptr;
        chosen.result = dialog->GetResult(&item);
        if (SUCCEEDED(chosen.result) && item) {
            PWSTR path = nullptr;
            chosen.result = item->GetDisplayName(SIGDN_FILESYSPATH, &path);
            if (SUCCEEDED(chosen.result) && path) {
                chosen.path = path;
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }
    // A dialog opened meanwhile, after close(), is that one's.
    if (dialog_ == dialog)
        dialog_ = nullptr;
    dialog->Release();
    return chosen;
}

void FileDialog::close() {
    if (IFileDialog* dialog = dialog_) {
        dialog_ = nullptr;
        dialog->Close(HRESULT_FROM_WIN32(ERROR_CANCELLED));
    }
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

std::wstring dropped_file(HDROP drop) {
    std::wstring path;
    if (DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0) > 0) {
        const UINT n = DragQueryFileW(drop, 0, nullptr, 0);
        path.resize(n + 1);
        path.resize(DragQueryFileW(drop, 0, path.data(), n + 1));
    }
    DragFinish(drop);
    return path;
}
} // namespace convolver::vst3::win
