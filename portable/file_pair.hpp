// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-19: a left and a right IR file played as one filter, as the windows
// name and carry it. A pair is one path, the left file's with " + " and the
// right file's name after it ("/irs/Hall L.wav + Hall R.wav"; the right
// file's whole path where it is in another folder), so a request, the Convolver
// log, Reload and the Recent Filters list carry it as they carry a file's.
// Names alone: nothing here reads a file. Private to Convolver.
#include <optional>
#include <string>
#include <string_view>

namespace convolver::detail {
enum class Side { none, left, right };
// Which side a file's name says it is, by its ending: L or R, or left or
// right, after a space or a mark (_ - . or a bracket), after a lower-case
// letter or digit where the side is a capital ("HallL"), or as the whole
// name. A sample rate after it is passed over ("Hall L 48k.wav").
Side side_of(std::string_view filename);
// The name the other side's file would have, spelled alike ("Hall_right.wav"
// for "Hall_left.wav"); empty for a name that says no side.
std::string other_side(std::string_view filename);
// The name with its side left out ("Hall 48k.wav" for "Hall L 48k.wav"),
// and as it is where it says none.
std::string without_side(std::string_view filename);
// The stem without the last usual sample rate in it, however that is written
// (48000, 48k, 48 kHz, 44.1k, 44k1, 44), and as it is where it names none.
std::string without_rate(std::string_view stem);
// Whether the name ends as a sound file's does, in any letter case.
bool sound_file_name(std::string_view filename);

struct FilePair {
    std::string left, right; // UTF-8 paths.
    bool operator==(const FilePair&) const = default;
};
std::string pair_path(const FilePair&);
// The two files of a pair's path; none for any other path.
std::optional<FilePair> split_pair(std::string_view path);
// The name a chosen file, folder or pair is shown by: its own, and
// "Hall (L + R).wav" for a pair, or both names where they differ in more
// than the side.
std::string chosen_name(std::string_view path);
// The path as text shows it: a pair's as chosen_name() in the left file's
// folder, any other as it is.
std::string shown_path(const std::string& path);
} // namespace convolver::detail
