// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"
#include <atomic>
#include <filesystem>
#include <memory>
#include <utility>
#include <vector>

namespace convolver::detail {
// The loader and the background watcher must compare the same observations.
HostFileStamp file_stamp(const std::filesystem::path& path);

inline bool same_basic_stamp(const HostFileStamp& a, const HostFileStamp& b) noexcept {
    return a.available == b.available && a.modified == b.modified && a.size == b.size &&
           a.target == b.target;
}

// Owned exclusively by the sampler thread. A poll drains notifications
// since the last check, including writes which restore the original time.
// A watch may cover only some paths. Always sample every file as well.
class FileEvents {
  public:
    explicit FileEvents(const std::vector<std::filesystem::path>& paths,
                        const std::atomic<bool>* stopped = nullptr) noexcept;
    bool basic_only() const noexcept {
        return basic_;
    }
    ~FileEvents();
    using Stamps = std::vector<HostFileStamp>;
    Stamps scan(const std::vector<std::filesystem::path>& paths, std::uint64_t& writes);
    void baseline(Stamps stamps) {
        reference_ = std::move(stamps);
    }
    bool covered() const noexcept;

  private:
    void subscribe(const std::vector<std::filesystem::path>& paths) noexcept;
    bool poll() noexcept;
    const std::atomic<bool>* stopped_;
    bool basic_ = false;
    Stamps reference_;
    unsigned until_check_ = 0;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace convolver::detail
