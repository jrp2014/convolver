// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-20: an aligned copy of a .cfg, which holds the trims, delays and
// polarities set in Speakers as its own route gains and output delays
// (docs/project/plans/2026-12-26-outputs-panel.md#keeping-an-alignment-in-a-cfg).
// Control or worker thread only: it reads and writes files.
#include "alignment.hpp"
#include "host_instance.hpp"
#include "sound_files.hpp"
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace convolver {
// The .cfg `text`, read from `source`, with `plays` written in. Nothing else
// changes: comments, spacing, line endings and names stay as they are. Throws
// ConfigurationError for text that is no configuration, and an advised
// std::runtime_error for a number that a .cfg cannot hold closely enough.
std::string aligned_text(std::string_view text, const std::filesystem::path& source,
                         std::span<const HostOutputPlay> plays);

// What a copy is made of, taken under the instance's lock.
struct AlignedCopySource {
    std::shared_ptr<const Configuration> filter; // The one that plays.
    std::string path;                            // Its .cfg, as chosen (UTF-8).
    HostOutputs outputs;
};
// Why no copy can be made of what `filter` holds, on a host with `host_outputs`
// outputs (0 when not known), or empty, with `source` filled in.
Advice aligned_copy_source(const HostFilter& filter, std::size_t host_outputs,
                           AlignedCopySource& source);
// Where to offer to save it: beside the original (UTF-8, as chosen), under a
// name that nothing has yet: "main aligned.cfg", then "main aligned 2.cfg".
std::string aligned_copy_path(const std::string& original);
// The path chosen there, with .cfg added to a name without an extension.
std::string named_cfg(std::string path);
// Writes the copy to `path` (UTF-8), a new file beside the original, or for an
// empty `path` only finds out whether it could. Returns why not, or empty. The
// original is read again and must still be the filter that plays; no existing
// file is ever changed.
Advice save_aligned_copy(const AlignedCopySource& source, const std::string& path,
                         const detail::SoundFiles& reader);
// Both for what an instance holds, without its lock, which this takes only to
// read that. `host`: its configuration, when known. A copy written, or why
// one was not, goes to the log.
Advice save_aligned_copy(HostInstance& instance, const std::optional<HostLayout>& host,
                         const std::string& path, const detail::SoundFiles& reader);
} // namespace convolver
