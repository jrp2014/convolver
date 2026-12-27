// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"
#include <atomic>
#include <filesystem>
#include <string_view>

namespace convolver {
// The longest request, so that every setting of 256 outputs fits in one.
inline constexpr std::size_t max_control_request = 32768;
// One control thread and one stream pump. No descriptor or device API here.
class StreamControl {
  public:
    StreamControl(HostProcessor& processor, HostLayout layout,
                  std::vector<std::filesystem::path> files);
    // One bounded NDJSON record without the newline. Control thread only.
    std::string request(std::string_view line);
    // Pump thread, after reading a complete block, outside process().
    // Publishing may reclaim memory. The pump is not a device callback.
    void begin_block() noexcept;
    void end_block() noexcept;

  private:
    struct State {
        HostSettings settings;
        bool bypass = false;
        HostOutputs outputs; // EDGE-20: names and saving have no part here.
        std::size_t filter = 0;
        std::uint64_t revision = 0;
    };
    HostProcessor& processor_;
    HostLayout layout_;
    std::vector<std::filesystem::path> files_;
    State active_, queued_;
    std::optional<HostProcessor::Replacement> replacement_;
    std::atomic<bool> pending_{false};
    bool applying_ = false;
    std::string status();
};
} // namespace convolver
