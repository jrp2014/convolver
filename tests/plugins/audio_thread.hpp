// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-69: how the load-timing harness's audio thread waits for each
// callback, and the bare scheduler probe that times that waiting with no
// plug-in at all (docs/develop/load-timing.md#the-audio-threads-scheduling).
//
// Standard C++20 only: the system headers stay in audio_thread.cpp, so that
// windows.h's macros do not reach the tests that include this. The probe
// (scheduler_probe.cpp) compiles with that file alone, with one command on
// a Mac that has no Convolver build.
#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace convolver::plugin_test::audio_thread {
using Clock = std::chrono::steady_clock;
using Seconds = std::chrono::duration<double>;

// How the thread waits for each callback.
enum class Scheduling {
    // The thread as std::thread makes it: sleeps until 2 ms before the
    // callback is due and waits out the rest (every system before PERF-69).
    standard,
    // The same, at the user-interactive quality of service (macOS only).
    interactive,
    // The time-constraint policy Core Audio gives the threads that call an
    // Audio Unit or a VST3 host's audio callback, with the callback's period
    // (macOS only); sleeps until the callback is due.
    realtime,
    // Never sleeps: waits out the whole period, yielding. Late wakes here
    // mean the system took the processor itself away from the thread.
    spin,
};

const char* name(Scheduling);

// The kinds this system has, in the order the probe tries them.
std::vector<Scheduling> available();

// What the audio thread uses unless told otherwise: on macOS the policy a
// host's audio thread runs with (PERF-69); elsewhere the standard thread,
// which qualified on Linux and, with PERF-62's timer, on Windows.
Scheduling host_like();

// PERF-62: sleeps until about `t`; on Windows on a high-resolution waitable
// timer (see audio_thread.cpp).
class Sleeper final {
  public:
    Sleeper();
    ~Sleeper();
    Sleeper(const Sleeper&) = delete;
    Sleeper& operator=(const Sleeper&) = delete;
    void until(Clock::time_point t) const;

  private:
    [[maybe_unused]] void* timer_ = nullptr; // Windows' HANDLE.
};

// Sets up the thread that constructs it to wait for callbacks `period`
// apart, as `wanted` says, and then waits for each. Where the system refuses
// what was wanted, the thread waits as `standard` does and description()
// says why. Construct it on the audio thread itself.
class Pacer final {
  public:
    Pacer(Scheduling wanted, Seconds period);
    Pacer(const Pacer&) = delete;
    Pacer& operator=(const Pacer&) = delete;

    Scheduling wanted() const {
        return wanted_;
    }
    Scheduling got() const {
        return got_;
    }
    // What the thread runs with, in words, and why when it is not what was wanted.
    const std::string& description() const {
        return description_;
    }

    // Returns at `due` or as soon after as the system wakes the thread.
    void until(Clock::time_point due) const;

    // While `on`, the thread plays callbacks back to back (PERF-14's fill),
    // so a time-constraint thread drops to standard scheduling meanwhile
    // rather than run far past its computation, for which the system may
    // demote it; off again restores the policy.
    void unpaced(bool on);

  private:
    bool apply_realtime();
    std::uint64_t ticks(Seconds s) const; // Mach absolute time units.
    Scheduling wanted_, got_;
    [[maybe_unused]] Seconds period_;
    std::uint32_t numer_ = 1, denom_ = 1;
    std::string description_;
    Sleeper sleeper_;
};

// PERF-69: what one way of waiting gave with no plug-in at all. Each
// callback is empty, so a late one is late only because the thread woke late.
struct Probe {
    Scheduling wanted = Scheduling::standard;
    std::string description; // As the Pacer gave it.
    std::size_t callbacks = 0;
    std::size_t late = 0;                  // Woke after the next callback was due.
    std::vector<double> wakes;             // Seconds from due to waking, in order.
    double median = 0, p99 = 0, worst = 0; // Of wakes, in seconds.
};

// Plays empty callbacks `period` apart for `length` on a thread of its own
// that waits as `wanted` says, as the load-timing renderer's thread does
// (a late callback restarts the schedule from its end).
Probe probe(Scheduling wanted, Seconds period, Seconds length);

// The probe's table: one line for each way of waiting.
std::string probe_table(const std::vector<Probe>& probes);
} // namespace convolver::plugin_test::audio_thread
