// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// VST3-11, AU-6: the filter files recently loaded in a Convolver window, kept
// per user in a small text file in Convolver's application-data folder, so
// every host and instance shares them and no project holds them (jrp, 25
// October 2026; docs/archive/plans/2026-10-24-plugin-editor.md#what-the-window-does).
// One UTF-8 path per line, newest first. Control thread only (a window's main
// thread): never from audio processing.
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace convolver {
// How many files the list keeps.
inline constexpr std::size_t recent_files_kept = 10;
// The list's file, recent-filters.txt (PLUG-29): on macOS in
// ~/Library/Application Support/Convolver/, not with the log in
// ~/Library/Logs, which a user may clear as diagnostics; elsewhere in the
// log's folder, which is already the platform's per-user application data
// (%LOCALAPPDATA%\Convolver, $XDG_STATE_HOME/convolver). When CONVOLVER_LOG
// is set, beside the log it names, so a test or support run keeps both in
// one folder of its own; empty when it is set empty, or when there is no home
// folder.
std::filesystem::path recent_files_path();
// Where Convolver 1.2 and earlier kept the list, when that differs from
// recent_files_path() (macOS without CONVOLVER_LOG: the log's folder);
// otherwise empty. While the list's file does not exist yet, the list is
// read from this file once: the first read copies it to recent_files_path()
// and removes it, and so does any save.
std::filesystem::path earlier_recent_files_path();
// The files, newest first; empty when there is no list or it cannot be read.
std::vector<std::string> recent_files() noexcept;
// Puts `path` (UTF-8) first, removing an older entry for it and keeping
// recent_files_kept. The file is replaced whole (written beside it, then
// renamed over it), so a reader never sees half a list; two windows saving
// at once can lose one of the two new entries. A path holding a line break
// is not kept. Returns whether the list was saved.
bool remember_recent_file(const std::string& path) noexcept;
// EDGE-19: the same for a file reached by stepping through its folder, in
// place of `last`, the one the step before reached (empty for the first), so
// that a run of steps through a folder leaves one entry. A file already further down the list
// keeps its place there in case the run goes on.
bool remember_recent_step(const std::string& path, const std::string& last) noexcept;
// Empties the list (the Choose Filter menu's Clear Recent). Returns whether it was saved.
bool forget_recent_files() noexcept;
} // namespace convolver
