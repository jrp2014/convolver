// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-69: how the load-timing harness's audio thread waits for each
// callback, and the bare scheduler probe that times that waiting with no
// plug-in at all (docs/develop/load-timing.md#the-audio-threads-scheduling).
//
// Self-contained, standard C++20 and the system's own headers, so that the
// probe (scheduler_probe.cpp) compiles on its own with one command on a Mac
// that has no Convolver build.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <mach/mach_error.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <pthread.h>
#include <pthread/qos.h>
#endif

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

inline const char* name(Scheduling s) {
    switch (s) {
    case Scheduling::standard:
        return "standard";
    case Scheduling::interactive:
        return "interactive";
    case Scheduling::realtime:
        return "realtime";
    case Scheduling::spin:
        return "spin";
    }
    return "?";
}

// The kinds this system has, in the order the probe tries them.
inline std::vector<Scheduling> available() {
#if defined(__APPLE__)
    return {Scheduling::standard, Scheduling::interactive, Scheduling::realtime, Scheduling::spin};
#else
    return {Scheduling::standard, Scheduling::spin};
#endif
}

// What the audio thread uses unless told otherwise: on macOS the policy a
// host's audio thread runs with (PERF-69); elsewhere the standard thread,
// which qualified on Linux and, with PERF-62's timer, on Windows.
inline Scheduling host_like() {
#if defined(__APPLE__)
    return Scheduling::realtime;
#else
    return Scheduling::standard;
#endif
}

// PERF-62: sleeps until about `t`. Windows' default timer wakes a sleeping
// thread only at its tick, about 15.6 ms, so std::this_thread::sleep_until
// woke the audio thread as much as 12-15 ms after a callback was due, and
// every Windows entry was not qualified. A high-resolution waitable timer
// (Windows 10 1803 and later) wakes within about a millisecond without
// changing the timer resolution of the whole system, as timeBeginPeriod
// would; where one cannot be made, set or waited for, this falls back to
// sleep_until.
class Sleeper final {
  public:
    Sleeper() {
#if defined(_WIN32) && defined(CREATE_WAITABLE_TIMER_HIGH_RESOLUTION)
        timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                        TIMER_ALL_ACCESS);
#endif
    }
    ~Sleeper() {
#if defined(_WIN32)
        if (timer_)
            CloseHandle(timer_);
#endif
    }
    Sleeper(const Sleeper&) = delete;
    Sleeper& operator=(const Sleeper&) = delete;
    void until(Clock::time_point t) const {
#if defined(_WIN32)
        if (timer_) {
            const auto left = t - Clock::now();
            if (left <= Clock::duration::zero())
                return;
            // A negative due time is relative, in units of 100 ns.
            LARGE_INTEGER due;
            due.QuadPart = -std::chrono::duration_cast<
                                std::chrono::duration<long long, std::ratio<1, 10000000>>>(left)
                                .count();
            if (due.QuadPart == 0)
                return;
            // A timer that cannot be set or waited for falls back to
            // sleep_until, rather than leave the caller to spin.
            if (SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE) &&
                WaitForSingleObject(timer_, INFINITE) == WAIT_OBJECT_0)
                return;
        }
#endif
        std::this_thread::sleep_until(t);
    }

  private:
#if defined(_WIN32)
    HANDLE timer_ = nullptr;
#endif
};

// Sets up the thread that constructs it to wait for callbacks `period`
// apart, as `wanted` says, and then waits for each. Where the system refuses
// what was wanted, the thread waits as `standard` does and description()
// says why. Construct it on the audio thread itself.
class Pacer final {
  public:
    Pacer(Scheduling wanted, [[maybe_unused]] Seconds period) : wanted_(wanted), got_(wanted) {
#if defined(__APPLE__)
        char text[160];
#endif
        switch (wanted) {
        case Scheduling::standard:
            description_ = "the thread's standard scheduling, sleeping until 2 ms before each "
                           "callback and waiting out the rest";
            return;
        case Scheduling::spin:
            description_ = "the thread's standard scheduling, never sleeping";
            return;
        case Scheduling::interactive:
#if defined(__APPLE__)
            if (const int e = pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
                e != 0) {
                got_ = Scheduling::standard;
                std::snprintf(text, sizeof text,
                              "standard scheduling: the user-interactive quality of service "
                              "was refused (error %d)",
                              e);
                description_ = text;
                return;
            }
            description_ = "the user-interactive quality of service, sleeping until 2 ms before "
                           "each callback and waiting out the rest";
#else
            got_ = Scheduling::standard;
            description_ = "standard scheduling: quality of service is macOS's alone";
#endif
            return;
        case Scheduling::realtime: {
#if defined(__APPLE__)
            mach_timebase_info_data_t base{};
            mach_timebase_info(&base);
            numer_ = base.numer;
            denom_ = base.denom;
            // As Core Audio sets a device's IO thread: the callback's period,
            // the computation it may need in each (the harness's own limit
            // for a call, half the period), and the period as its deadline.
            thread_time_constraint_policy_data_t policy{};
            policy.period = static_cast<uint32_t>(ticks(period));
            policy.computation = static_cast<uint32_t>(ticks(period / 2));
            policy.constraint = static_cast<uint32_t>(ticks(period));
            policy.preemptible = TRUE;
            const kern_return_t k = thread_policy_set(
                pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY,
                reinterpret_cast<thread_policy_t>(&policy), THREAD_TIME_CONSTRAINT_POLICY_COUNT);
            if (k != KERN_SUCCESS) {
                got_ = Scheduling::standard;
                std::snprintf(text, sizeof text,
                              "standard scheduling: the time-constraint policy was refused (%s)",
                              mach_error_string(k));
                description_ = text;
                return;
            }
            std::snprintf(text, sizeof text,
                          "the time-constraint policy (period %.2f ms, computation %.2f ms), "
                          "sleeping until each callback is due",
                          period.count() * 1000, period.count() * 500);
            description_ = text;
#else
            got_ = Scheduling::standard;
            description_ = "standard scheduling: the time-constraint policy is macOS's alone";
#endif
            return;
        }
        }
    }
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
    void until(Clock::time_point due) const {
        switch (got_) {
        case Scheduling::spin:
            break;
        case Scheduling::realtime:
#if defined(__APPLE__)
        {
            // A time-constraint thread is woken at its deadline, without the
            // slack the system may add to an ordinary thread's timer.
            const auto left =
                std::chrono::duration_cast<std::chrono::nanoseconds>(due - Clock::now()).count();
            if (left > 0)
                mach_wait_until(mach_absolute_time() +
                                ticks(Seconds(static_cast<double>(left) * 1e-9)));
        }
#endif
        break;
        case Scheduling::standard:
        case Scheduling::interactive:
            // Even a precise timer can wake a millisecond or so late, which
            // would show as late callbacks the plug-in did not cause.
            sleeper_.until(due - std::chrono::milliseconds(2));
            break;
        }
        // The rest, and any rounding in the clocks' conversion.
        while (Clock::now() < due)
            std::this_thread::yield();
    }

  private:
#if defined(__APPLE__)
    // Mach absolute time units in `s`.
    std::uint64_t ticks(Seconds s) const {
        return static_cast<std::uint64_t>(s.count() * 1e9 * denom_ / numer_);
    }
    std::uint32_t numer_ = 1, denom_ = 1;
#endif
    Scheduling wanted_, got_;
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
inline Probe probe(Scheduling wanted, Seconds period, Seconds length) {
    Probe p;
    p.wanted = wanted;
    const auto count = static_cast<std::size_t>(std::ceil(length / period));
    p.wakes.reserve(count);
    std::thread t([&] {
        const Pacer pacer(wanted, period);
        p.description = pacer.description();
        const auto step = std::chrono::duration_cast<Clock::duration>(period);
        auto due = Clock::now() + step;
        for (std::size_t i = 0; i < count; ++i) {
            pacer.until(due);
            const auto woke = Clock::now();
            p.wakes.push_back(Seconds(woke - due).count());
            const auto next = due + step;
            if (woke > next)
                ++p.late;
            due = woke > next ? woke : next;
        }
    });
    t.join();
    p.callbacks = p.wakes.size();
    if (!p.wakes.empty()) {
        auto sorted = p.wakes;
        std::sort(sorted.begin(), sorted.end());
        const auto at = [&](double q) {
            return sorted[std::min(sorted.size() - 1, static_cast<std::size_t>(
                                                          q * static_cast<double>(sorted.size())))];
        };
        p.median = at(0.5);
        p.p99 = at(0.99);
        p.worst = sorted.back();
    }
    return p;
}

// The probe's table: one line for each way of waiting.
inline std::string probe_table(const std::vector<Probe>& probes) {
    std::string text = "  waiting       callbacks  late  wake ms: median      99%    worst  "
                       "thread\n";
    for (const auto& p : probes) {
        char line[512];
        std::snprintf(line, sizeof line, "  %-12s %10zu %5zu %16.3f %8.3f %8.3f  %s\n",
                      name(p.wanted), p.callbacks, p.late, p.median * 1000, p.p99 * 1000,
                      p.worst * 1000, p.description.c_str());
        text += line;
    }
    return text;
}
} // namespace convolver::plugin_test::audio_thread
