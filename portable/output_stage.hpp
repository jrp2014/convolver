// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-20: what each output plays after the filter, Gain, Mix and bypass: a
// delay, then one factor for trim, polarity, mute and solo. Private to
// HostProcessor, which owns one and calls its audio side from process().
//
// Nothing here is ever louder than what comes in: the factor is between -1
// and 1, it ramps on a straight line from the value playing to its target,
// and a delay changes by a crossfade whose shares add up to 1.
#pragma once
#include "convolver/host.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace convolver::detail {
class OutputStage {
  public:
    // What one output played in a chunk, for the meters and the silence flag.
    struct Played {
        float peak = 0;
        std::uint64_t overs = 0;
        bool zero = true;
    };

    // `ramp` and `crossfade`: how many frames a factor and a delay take to
    // change; `chunk`: the most frames process() is given at once.
    OutputStage(std::size_t outputs, std::size_t most_delay, std::size_t chunk, std::size_t ramp,
                std::size_t crossfade)
        : most_delay_(most_delay), size_(most_delay + chunk), ramp_(ramp), crossfade_(crossfade),
          channels_(outputs), line_(outputs * size_) {
        for (auto& set : sets_)
            set.resize(outputs);
    }

    // Control side, one call at a time: what every output plays from the
    // audio thread's next call, all of them from the same frame. Outputs past
    // the end of `plays` are neutral, and any past the processor's are
    // ignored. Never waits, allocates or fails.
    void set(std::span<const HostOutputPlay> plays) noexcept {
        auto& to = sets_[back_];
        bool delayed = false;
        for (std::size_t c = 0; c < to.size(); ++c) {
            const auto play = c < plays.size() ? plays[c] : HostOutputPlay{};
            // A factor that is not a number is silence, never full level.
            to[c] = {std::isfinite(play.gain) ? std::clamp(play.gain, -1., 1.) : 0.,
                     std::min(play.delay, most_delay_)};
            delayed = delayed || to[c].delay;
        }
        if (delayed)
            tail_.store(most_delay_, std::memory_order_relaxed);
        back_ =
            offered_.exchange(static_cast<std::uint8_t>(back_ | fresh), std::memory_order_acq_rel) &
            index;
    }
    // Any thread: how much longer than the filter's the tail is. The longest
    // delay from the first one set, so that neither a longer delay nor going
    // back to none makes a tail the host has read too short.
    std::size_t tail() const noexcept {
        return tail_.load(std::memory_order_relaxed);
    }

    // Audio side.

    // At the start of a call: the newest set, if there is one. `at_once`,
    // before any audio since construction or reset(): with nothing to ramp
    // from, its values play from the first frame.
    void adopt(bool at_once) noexcept {
        if (offered_.load(std::memory_order_relaxed) & fresh) {
            front_ = offered_.exchange(front_, std::memory_order_acq_rel) & index;
            for (std::size_t c = 0; c < channels_.size(); ++c) {
                auto& channel = channels_[c];
                const auto& play = sets_[front_][c];
                if (play.gain != channel.target) {
                    channel.from = channel.gain;
                    channel.target = play.gain;
                    channel.ramping = ramp_;
                }
                channel.wanted = play.delay;
            }
            if (!writing_) {
                writing_ = true;
                filled_ = 0;
            }
        }
        if (at_once)
            settle();
    }
    // The stream starts again: no history, and nothing left to ramp.
    void reset() noexcept {
        if (writing_)
            std::ranges::fill(line_, 0.f);
        position_ = 0;
        settle();
    }
    // Output `c`, `n` frames of it in place; null for one the host gave no
    // buffer, which reads as silence. Nothing while the output is neutral:
    // its samples are untouched.
    template <class T>
    std::optional<Played> process(std::size_t c, T* run, std::size_t n) noexcept {
        // Nothing was ever set, so an instance that adjusts nothing does no
        // work here.
        if (!writing_)
            return std::nullopt;
        auto& channel = channels_[c];
        float* const line = line_.data() + c * size_;
        // From here on always written, so that a delay finds real audio there.
        const auto first = std::min(n, size_ - position_);
        if (run) {
            const auto keep = [](const T* from, std::size_t count, float* to) noexcept {
                for (std::size_t t = 0; t < count; ++t)
                    to[t] = static_cast<float>(from[t]);
            };
            keep(run, first, line + position_);
            keep(run + first, n - first, line);
        } else {
            std::fill_n(line + position_, first, 0.f);
            std::fill_n(line, n - first, 0.f);
        }
        const bool steady = !channel.ramping && !channel.fading && channel.wanted == channel.delay;
        if (steady && channel.gain == 1 && !channel.delay)
            return std::nullopt;
        if (!run) {
            for (std::size_t t = 0; t < n && !channel.settled(); ++t)
                step(channel, t);
            return std::nullopt;
        }
        // The sample `delay` frames before frame t: the host's own at none,
        // so that a double keeps its precision.
        const auto read = [&](std::size_t delay, std::size_t t) noexcept -> double {
            if (!delay)
                return run[t];
            const auto at = position_ + t + size_ - delay;
            return line[at < size_ ? at : at < 2 * size_ ? at - size_ : at - 2 * size_];
        };
        Played played;
        const auto put = [&](std::size_t t, double value) noexcept {
            const auto sample = static_cast<T>(value);
            const T magnitude = std::abs(sample);
            played.peak = std::max(played.peak, static_cast<float>(magnitude));
            played.overs += magnitude > T(1) ? 1 : 0;
            played.zero = played.zero && sample == 0;
            run[t] = sample;
        };
        if (steady) {
            const auto gain = channel.gain;
            const auto delay = channel.delay;
            for (std::size_t t = 0; t < n; ++t)
                put(t, gain * read(delay, t));
            return played;
        }
        for (std::size_t t = 0; t < n; ++t) {
            const auto now = step(channel, t);
            double value = read(now.delay, t);
            if (now.share < 1)
                value = std::lerp(read(now.before, t), value, now.share);
            put(t, now.gain * value);
        }
        return played;
    }
    // After every output's process() for a chunk of `n` frames.
    void advance(std::size_t n) noexcept {
        position_ = (position_ + n) % size_;
        if (writing_)
            filled_ = std::min(most_delay_, filled_ + n);
    }

  private:
    struct Channel {
        double gain = 1, from = 1, target = 1;
        std::size_t ramping = 0; // Frames until `gain` is `target`.
        // The delay playing and, while `fading`, the one it fades to.
        // `wanted` waits for a crossfade to end before the next one starts,
        // and for the line to hold that much of what played.
        std::size_t delay = 0, next = 0, wanted = 0;
        std::size_t fading = 0; // Frames until `next` alone plays.
        bool settled() const noexcept {
            return !ramping && !fading && wanted == delay;
        }
    };
    // Frame `t` of the chunk: its factor, the delay it reads and that one's share, the
    // rest being read at `before`.
    struct Frame {
        double gain, share;
        std::size_t delay, before;
    };
    Frame step(Channel& channel, std::size_t t) const noexcept {
        // std::lerp stays between its ends and reaches each exactly.
        if (channel.ramping) {
            --channel.ramping;
            channel.gain =
                std::lerp(channel.target, channel.from,
                          static_cast<double>(channel.ramping) / static_cast<double>(ramp_));
        }
        if (!channel.fading && channel.wanted != channel.delay && filled_ + t >= channel.wanted) {
            channel.next = channel.wanted;
            channel.fading = crossfade_;
        }
        if (!channel.fading)
            return {channel.gain, 1, channel.delay, channel.delay};
        --channel.fading;
        const Frame frame{channel.gain,
                          1 - static_cast<double>(channel.fading) / static_cast<double>(crossfade_),
                          channel.next, channel.delay};
        if (!channel.fading)
            channel.delay = channel.next;
        return frame;
    }
    // The stream starts: what came before it is silence, which the line holds.
    void settle() noexcept {
        filled_ = most_delay_;
        for (auto& channel : channels_) {
            channel.gain = channel.target;
            channel.delay = channel.wanted;
            channel.ramping = channel.fading = 0;
        }
    }

    const std::size_t most_delay_, size_, ramp_, crossfade_;
    // Three sets change hands without a lock: the control side fills one,
    // the audio thread plays from one, and `offered_` holds the third, marked
    // `fresh` while the audio thread has not taken it.
    static constexpr std::uint8_t index = 3, fresh = 4;
    static_assert(std::atomic<std::uint8_t>::is_always_lock_free);
    std::array<std::vector<HostOutputPlay>, 3> sets_;
    std::uint8_t back_ = 0, front_ = 1; // Control side's, audio thread's.
    std::atomic<std::uint8_t> offered_{2};
    std::atomic<std::size_t> tail_{0};
    std::vector<Channel> channels_;
    // `size_` frames for each output, whose next one goes to `position_`.
    std::vector<float> line_;
    std::size_t position_ = 0;
    // Whether the line is written, from the first set the audio thread takes,
    // and how many frames before `position_` it holds, up to the longest delay.
    bool writing_ = false;
    std::size_t filled_ = 0;
};
} // namespace convolver::detail
