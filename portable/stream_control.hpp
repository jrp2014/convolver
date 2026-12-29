// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"
#include <array>
#include <atomic>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace convolver {
// The longest request, so that every setting of 256 outputs fits in one.
inline constexpr std::size_t max_control_request = 32768;
// A filter file as it plays on a stream of this layout, with its gains and its
// loudness (EDGE-4). Throws what load_configuration() does.
HostPlayback stream_playback(const std::filesystem::path& file, const HostLayout& layout);
// One control thread and one stream pump. No descriptor or device API here.
class StreamControl {
  public:
    // `processor` plays `first`, the first of `files`.
    StreamControl(HostProcessor& processor, HostLayout layout,
                  std::vector<std::filesystem::path> files, const HostPlayback& first);
    // One bounded NDJSON record without the newline. Control thread only.
    std::string request(std::string_view line);
    // Pump thread, after reading a complete block, outside process().
    // Publishing may reclaim memory. The pump is not a device callback.
    void begin_block() noexcept;
    void end_block() noexcept;

  private:
    // EDGE-4: a filter the processor holds.
    struct Held {
        std::size_t file = 0;
        FilterGains gains;
        std::optional<double> level_db; // HostPlayback::level_db
        double offset_db = 0;           // HostPlayback::offset_db
    };
    struct State {
        HostSettings settings;
        bool bypass = false;
        HostOutputs outputs; // EDGE-20: names and saving have no part here.
        // EDGE-4: the filters in slots A and B, and the one to be heard.
        std::array<std::optional<Held>, 2> slots;
        std::size_t plays = 0;
        bool match_levels = true; // As the plug-ins' windows start a comparison.
        std::uint64_t revision = 0;
    };
    HostProcessor& processor_;
    HostLayout layout_;
    std::vector<std::filesystem::path> files_;
    // Only the control thread writes these, while the pump is idle between
    // updates. Until the pump clears pending_, status reports previous_.
    State previous_, queued_;
    std::optional<HostProcessor::Replacement> replacement_;
    std::size_t replaced_ = 0;               // The slot it is for.
    std::optional<HostPlayback> left_alone_; // What stays when the other is removed.
    std::optional<HostPlayback> settled_;    // The same from the next group on.
    std::atomic<bool> pending_{false};
    bool applying_ = false;
    std::string status();
    // What each filter plays at.
    static std::array<HostSideLevel, 2> levels(const State& state);
    // `state` without the filter in `slot`, the other as loud as it was.
    void remove(State& state, std::size_t slot);
};
} // namespace convolver
