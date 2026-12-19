// SPDX-License-Identifier: GPL-2.0-or-later
// Impulse-response decoding through libsndfile and the production decoder. The
// input is written to one harness-owned file in a private temporary directory;
// configuration text is not followed, so no other file is opened.
#include "config_parse.hpp"
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace {
// ROBUST-23: in memory where the system offers it, even when TMPDIR names a
// folder on disk. One overnight campaign stopped with the harness still in
// open() for this file after 3 seconds, before libsndfile read a byte, most
// likely a stall of the runner's disk.
std::filesystem::path make_dir(const std::filesystem::path& parent) {
    const auto dir =
        parent / ("convolver-fuzz-ir-" +
                  std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(dir);
    return dir;
}
std::filesystem::path make_scratch_dir() {
#ifndef _WIN32
    std::error_code ec;
    if (std::filesystem::is_directory("/dev/shm", ec)) {
        try {
            return make_dir("/dev/shm");
        } catch (const std::filesystem::filesystem_error&) {
            // No /dev/shm, or not writable here: the temporary folder.
        }
    }
#endif
    return make_dir(std::filesystem::temp_directory_path());
}
struct Scratch {
    std::filesystem::path dir = make_scratch_dir();
    ~Scratch() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};
const std::filesystem::path& scratch() {
    static const Scratch owned;
    static const auto path = owned.dir / "input.wav";
    return path;
}
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    {
        std::ofstream file(scratch(), std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
        if (!file)
            return 0;
    }
    try {
        const auto reader = convolver::detail::libsndfile_files().open(scratch());
        std::size_t budget = 0;
        const auto cfg = convolver::detail::decode_audio_filter(*reader, budget, {scratch(), 0, 0});
        if (cfg.paths.size() != reader->info().channels ||
            budget > convolver::detail::max_decoded_samples)
            std::abort();
    } catch (const std::runtime_error&) {
        // Includes ConfigurationError and libsndfile/WAV validation failures.
    }
    return 0;
}
