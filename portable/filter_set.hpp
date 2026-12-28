// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-19 (jrp, 28 December 2026): the filters the plug-in windows bring in
// without a .cfg or a list: a left and a right IR file as one filter
// (file_pair.hpp), a folder of sample rates as one list, and the previous and
// next filter in a folder. Nothing is written, and what is loaded is what the
// same channels in one file, or the same files in a list, would give, so the
// saved state is the one those have. For the adapters with windows, as
// chosen_file.hpp; the command line and LV2 take one file at a time. Reads
// files: control or worker thread only, never audio processing.
#include "advice.hpp"
#include "chosen_file.hpp"
#include "sound_files.hpp"
#include <cstddef>
#include <string>
#include <vector>

namespace convolver {
// `reader`, reading `chosen` (UTF-8) too when it is a pair's path or a folder
// (SoundFiles::entries and joined); `reader` as it is for any other path. A
// folder is searched here, once: its list where it has one, else its .cfg
// files, else its IR files, in order of sample rate. One that cannot be taken
// for one filter is refused when it is read, saying why.
detail::SoundFiles chosen_reader(const detail::SoundFiles& reader, const std::string& chosen);

// The filter files of a folder: one kind of them, in the order the windows
// step through them (names in natural order, letter case aside).
struct FolderStep {
    std::string path; // The filter to load; empty where no other one suits.
    // Its place among the folder's filters of that kind, from 1.
    std::size_t position = 0, count = 0;
    // The ones passed over on the way, which do not suit the host.
    struct Skipped {
        std::string name, reason;
        bool operator==(const Skipped&) const = default;
    };
    std::vector<Skipped> skipped;
};
// The filter after `current` (or before it), of its kind, in its folder,
// going round at the end; the first or last of a folder where `current` is a
// folder. A left and a right file count as one. `check` as for
// read_chosen_request(): files are passed over only for a settled host. One
// that cannot be read is not passed over, so its load says what is wrong.
// Throws an AdvisedError where the folder cannot be read or holds none.
FolderStep step_in_folder(const std::string& current, bool forward, const ChosenFileCheck& check,
                          const detail::SoundFiles& reader);

// What a window does with the files or folder just chosen or dropped: load
// `path`, ask `title` and `text` first and load the answer's path, or refuse.
struct FilterChoice {
    std::string path;
    std::string title, text;
    struct Answer {
        std::string label, path;
    };
    std::vector<Answer> answers; // In order, without Cancel, which loads nothing.
    Advice refusal;
};
FilterChoice choose_filter_files(const std::vector<std::string>& paths,
                                 const std::optional<HostLayout>& host,
                                 const detail::SoundFiles& reader);
} // namespace convolver
