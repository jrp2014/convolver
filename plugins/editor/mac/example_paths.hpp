// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <filesystem>

namespace convolver::view {
// REL-46: both plug-ins use the Library they were installed in, even when
// the host's home directory is a sandbox container. In a ZIP the VST3 and
// Components folders are directly beside examples. Standalone builds have
// their own resources and can be moved anywhere.
inline std::filesystem::path mac_examples_folder(const std::filesystem::path& bundle) {
    if (bundle.empty())
        return {};
    const auto local = bundle / "Contents/Resources/Examples";
    std::error_code error;
    if (std::filesystem::is_directory(local, error))
        return local;
    const auto format = bundle.parent_path();
    if (format.filename() != "VST3" && format.filename() != "Components")
        return {};
    const auto parent = format.parent_path();
    const auto library = parent.parent_path().parent_path();
    if (library.filename() == "Library" && parent == library / "Audio/Plug-Ins")
        return library / "Application Support/Convolver/examples/try";
    return parent / "examples/try";
}
} // namespace convolver::view
