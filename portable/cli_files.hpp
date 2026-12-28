// SPDX-License-Identifier: GPL-2.0-or-later
// Private: what the modes of the convolver command line share: how a path that
// may name a pipe or a descriptor is read (IO-16, IO-17), a number an option
// takes, and the note about headerless filters.
#pragma once
#include "convolver/io.hpp"
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace convolver::cli {
// Whether a path names a pipe, socket or device rather than a file (the
// shell's <(command), /dev/stdin fed by a pipe, a named pipe), which can be
// read only once, from the start. Always false on Windows.
bool is_stream(const std::filesystem::path&);
#ifndef _WIN32
// The descriptor that /dev/stdin, /dev/stdout, /dev/stderr or /dev/fd/N names.
std::optional<int> named_descriptor(const std::filesystem::path&);
#endif
// The path to read a file by: for /dev/stdin or /dev/fd/N open on a regular
// file, that file's own path; otherwise the path itself.
std::filesystem::path readable_path(const std::filesystem::path&);
// The value `s` of `option`, an integer from `least` to `limit`; `example` is
// the value the fix suggests. Throws UsageError for any other text.
std::size_t count(std::string_view s, std::size_t limit, std::string_view option,
                  std::string_view example, std::size_t least = 1);
// A raw filter's sample type is an assumption, so say which one was used, for
// each headerless file `filter` names; `chosen`: with --raw-filter-format.
// Names are relative to the configuration's folder, so two filters with the
// same file name in different folders can be told apart.
void note_raw_filters(const std::vector<std::filesystem::path>& raw_filters,
                      const std::filesystem::path& filter, RawEncoding, int sample_rate,
                      bool chosen, bool from_pipe = false);
} // namespace convolver::cli
