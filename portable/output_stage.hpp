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
#include <limits>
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
          given_(outputs), held_(outputs), channels_(outputs), line_(outputs * size_),
          alone_(most_delay) {
        for (auto& set : sets_) {
            set.plays.resize(outputs);
            set.held.resize(outputs);
        }
    }

    // Control side, one call at a time: what every output plays from the
    // audio thread's next call, all of them from the same frame. Outputs past
    // the end of `plays` are neutral, and any past the processor's are
    // ignored. Never waits, allocates or fails.
    // `after`: the publication these come with. Until the audio thread plays
    // it alone and no delay can still read what came before, each output
    // keeps the delay and polarity it has and only gets quieter, so the
    // filters before never lose a mute or a trim of theirs. `heard`: the last
    // publication for which that held of every output, or one before it.
    // 0, for a processor's first filter: nothing waits.
    void set(std::span<const HostOutputPlay> plays, std::uint64_t after,
             std::uint64_t heard) noexcept {
        auto& to = sets_[back_];
        to.after = after;
        to.follows = given_after_;
        // For adopt(), when the audio thread missed a set whose filter it
        // plays: worked out here, from every set given.
        const bool given_heard = heard >= given_after_;
        given_after_ = after;
        bool delayed = false;
        for (std::size_t c = 0; c < given_.size(); ++c) {
            held_[c] = given_heard ? given_[c] : quieter(held_[c], given_[c]);
            const auto play = c < plays.size() ? plays[c] : HostOutputPlay{};
            // A factor that is not a number is silence, never full level.
            given_[c] = {std::isfinite(play.gain) ? std::clamp(play.gain, -1., 1.) : 0.,
                         std::min(play.delay, most_delay_)};
            to.plays[c] = given_[c];
            to.held[c] = quieter(held_[c], given_[c]);
            delayed = delayed || given_[c].delay;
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

    // At the start of a call: the newest set, if there is one. `playing`: the
    // newest publication that plays alone, or the one it replaces. `begun`: the
    // newest one heard at all. `at_once`, before any audio since construction
    // or reset(): with nothing to ramp from, its values play from the first frame.
    void adopt(bool at_once, std::uint64_t playing, std::uint64_t begun) noexcept {
        if (at_once)
            alone_ = most_delay_; // The line holds silence.
        if (offered_.load(std::memory_order_relaxed) & fresh) {
            // What the outputs do now is right for what is heard, unless the
            // set for that was missed.
            const auto before = sets_[front_].after;
            const bool known = before >= begun;
            front_ = offered_.exchange(front_, std::memory_order_acq_rel) & index;
            const auto& set = sets_[front_];
            const bool missed = before < set.follows;
            holding_ = false;
            for (std::size_t c = 0; c < channels_.size(); ++c) {
                auto& channel = channels_[c];
                auto held = set.held[c];
                if (known) {
                    held = quieter({channel.target, channel.wanted}, set.plays[c]);
                    // One missed, for a filter that is still to play, may mute it.
                    if (missed)
                        held = quieter(held, set.held[c]);
                }
                channel.wait = std::max(
                    {channel.delay, channel.next, channel.wanted, held.delay, set.plays[c].delay});
                channel.held = set.after > playing || (set.after && alone_ < channel.wait);
                holding_ = holding_ || channel.held;
                aim(channel, channel.held ? held : set.plays[c]);
            }
            if (!writing_) {
                writing_ = true;
                filled_ = 0;
            }
        }
        if (at_once) {
            release(true, playing);
            settle();
        }
    }
    // Before each chunk: whether one filter plays alone, `playing`, and has
    // since the last chunk. The outputs whose line it has filled as far as a
    // delay reads play what their set gives them. Returns how many frames
    // pass before another one does, for the chunk to end there.
    std::size_t release(bool alone, std::uint64_t playing) noexcept {
        counting_ = alone;
        if (!alone)
            alone_ = 0;
        std::size_t frames = std::numeric_limits<std::size_t>::max();
        const auto& set = sets_[front_];
        if (!holding_ || !alone || set.after > playing)
            return frames;
        holding_ = false;
        for (std::size_t c = 0; c < channels_.size(); ++c) {
            auto& channel = channels_[c];
            if (!channel.held)
                continue;
            if (alone_ >= channel.wait) {
                channel.held = false;
                aim(channel, set.plays[c]);
            } else {
                holding_ = true;
                frames = std::min(frames, channel.wait - alone_);
            }
        }
        return frames;
    }
    // During a blind pause, cover every delay that can still play the
    // outgoing filter, including a change in progress or held for release.
    std::size_t longest_delay() const noexcept {
        std::size_t longest = 0;
        for (const auto& channel : channels_)
            longest = std::max({longest, channel.delay, channel.fading ? channel.next : 0,
                                channel.wanted, channel.held ? channel.wait : 0});
        return longest;
    }
    // Once one filter plays alone: for how many frames at most an output plays
    // what came before, or changes to what its newest set gives it.
    std::size_t changing() const noexcept {
        std::size_t longest = 0;
        for (const auto& channel : channels_)
            longest = std::max(longest, channel.held ? channel.wait : 0);
        return longest + std::max(ramp_, crossfade_);
    }
    // The publication that the newest set taken came with.
    std::uint64_t awaited() const noexcept {
        return sets_[front_].after;
    }
    // Whether the longest delay reads nothing from before the filter that
    // plays alone.
    bool clear() const noexcept {
        return alone_ == most_delay_;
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
        if (counting_)
            alone_ = std::min(most_delay_, alone_ + n);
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
        // Whether it still plays its set's `held`, and for how many frames a
        // filter must have played alone before that ends.
        bool held = false;
        std::size_t wait = 0;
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
    // What `now` plays, no louder than `limit` lets it be.
    static HostOutputPlay quieter(HostOutputPlay now, const HostOutputPlay& limit) noexcept {
        if (std::abs(limit.gain) < std::abs(now.gain))
            now.gain = std::copysign(limit.gain, now.gain);
        return now;
    }
    void aim(Channel& channel, const HostOutputPlay& play) const noexcept {
        if (play.gain != channel.target) {
            channel.from = channel.gain;
            channel.target = play.gain;
            channel.ramping = ramp_;
        }
        channel.wanted = play.delay;
    }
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
        filled_ = alone_ = most_delay_;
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
    struct Set {
        std::vector<HostOutputPlay> plays, held; // `held` first, where adopt() must.
        std::uint64_t after = 0, follows = 0;    // The latter: `after` of the set given before.
    };
    std::array<Set, 3> sets_;
    std::uint8_t back_ = 0, front_ = 1; // Control side's, audio thread's.
    std::atomic<std::uint8_t> offered_{2};
    std::atomic<std::size_t> tail_{0};
    // Control side: the last set given, and what the outputs hold before it.
    std::vector<HostOutputPlay> given_, held_;
    std::uint64_t given_after_ = 0;
    std::vector<Channel> channels_;
    // `size_` frames for each output, whose next one goes to `position_`.
    std::vector<float> line_;
    std::size_t position_ = 0;
    // Whether the line is written, from the first set the audio thread takes,
    // and how many frames before `position_` it holds, up to the longest delay.
    bool writing_ = false;
    std::size_t filled_ = 0;
    // For how many of them, up to the longest delay, one filter has played
    // alone; whether it does now; and whether any channel is `held`.
    std::size_t alone_;
    bool counting_ = true, holding_ = false;
};
} // namespace convolver::detail
