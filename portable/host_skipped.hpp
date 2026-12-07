// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// ROBUST-16, ROBUST-17: host calls an adapter answered without playing the
// filter and without a processor to count them as faults (audio while not
// running, a block with no input or nowhere for its output), which would
// otherwise leave Status and the log as in a good run. The audio thread
// counts each kind; the control side logs the new counts, each kind at once
// the first time and then at most every skipped_log_interval, or whenever it
// asks (at each start and stop), so a lasting condition cannot fill the log.
// Private to the plug-in adapters.
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

namespace convolver::detail {
inline constexpr std::chrono::minutes skipped_log_interval{5};

template <std::size_t Kinds> class SkippedCalls {
  public:
    // Audio thread: one more call of `kind`. A relaxed count, never reset:
    // no lock, allocation or I/O.
    void count(std::size_t kind) noexcept {
        counts_[kind].fetch_add(1, std::memory_order_relaxed);
    }
    // Control side, one thread at a time (the adapter's control lock): for
    // each kind, the calls counted since it was last logged when a line is
    // due now, otherwise 0. A kind's first calls are due at once; later ones
    // once skipped_log_interval has passed since its last line, or whenever
    // `now`. What it returns counts as logged.
    std::array<std::uint64_t, Kinds> take(bool now) noexcept {
        std::array<std::uint64_t, Kinds> due{};
        const auto time = std::chrono::steady_clock::now();
        for (std::size_t kind = 0; kind < Kinds; ++kind) {
            const auto count = counts_[kind].load(std::memory_order_relaxed);
            if (count <= logged_[kind])
                continue;
            if (!now && logged_[kind] != 0 && time - logged_at_[kind] < skipped_log_interval)
                continue;
            due[kind] = count - logged_[kind];
            logged_[kind] = count;
            logged_at_[kind] = time;
        }
        return due;
    }
    // Control side, as take(): whether some calls are counted that take()
    // has not returned yet.
    bool pending() const noexcept {
        for (std::size_t kind = 0; kind < Kinds; ++kind)
            if (counts_[kind].load(std::memory_order_relaxed) > logged_[kind])
                return true;
        return false;
    }

  private:
    std::array<std::atomic<std::uint64_t>, Kinds> counts_{};
    std::array<std::uint64_t, Kinds> logged_{};
    std::array<std::chrono::steady_clock::time_point, Kinds> logged_at_{};
};

// "1 block", "2 blocks".
inline std::string blocks(std::uint64_t n) {
    return n == 1 ? "1 block" : std::to_string(n) + " blocks";
}

// The line for audio a host sent while Convolver was not running (not
// started, or starting it failed), in every format: `silence` when the
// adapter wrote silence (LV2's run() cannot refuse), otherwise it refused
// the calls and wrote nothing.
inline std::string not_running_line(std::uint64_t n, bool silence) {
    return "The host asked Convolver to process " + blocks(n) +
           " while it was not running (not started, or starting it failed), and Convolver " +
           (silence ? "played silence there." : "refused them, writing no output.") +
           " If the host did not start Convolver first, this is a fault in the host: report it "
           "to its developers, with the diagnostics.";
}
} // namespace convolver::detail
