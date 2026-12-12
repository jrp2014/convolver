// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-69: the audio thread's waiting and the bare scheduler probe; see
// audio_thread.hpp.
#include "audio_thread.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <thread>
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
const char* name(Scheduling s) {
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

std::vector<Scheduling> available() {
#if defined(__APPLE__)
    return {Scheduling::standard, Scheduling::interactive, Scheduling::realtime, Scheduling::spin};
#else
    return {Scheduling::standard, Scheduling::spin};
#endif
}

Scheduling host_like() {
#if defined(__APPLE__)
    return Scheduling::realtime;
#else
    return Scheduling::standard;
#endif
}

// PERF-62: Windows' default timer wakes a sleeping thread only at its tick,
// about 15.6 ms, so std::this_thread::sleep_until woke the audio thread as
// much as 12-15 ms after a callback was due, and every Windows entry was not
// qualified. A high-resolution waitable timer (Windows 10 1803 and later)
// wakes within about a millisecond without changing the timer resolution of
// the whole system, as timeBeginPeriod would; where one cannot be made, set
// or waited for, this falls back to sleep_until.
Sleeper::Sleeper() {
#if defined(_WIN32) && defined(CREATE_WAITABLE_TIMER_HIGH_RESOLUTION)
    timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                    TIMER_ALL_ACCESS);
#endif
}

Sleeper::~Sleeper() {
#if defined(_WIN32)
    if (timer_)
        CloseHandle(timer_);
#endif
}

void Sleeper::until(Clock::time_point t) const {
#if defined(_WIN32)
    if (timer_) {
        const auto left = t - Clock::now();
        if (left <= Clock::duration::zero())
            return;
        // A negative due time is relative, in units of 100 ns.
        LARGE_INTEGER due;
        due.QuadPart =
            -std::chrono::duration_cast<std::chrono::duration<long long, std::ratio<1, 10000000>>>(
                 left)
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

Pacer::Pacer(Scheduling wanted, Seconds period) : wanted_(wanted), got_(wanted), period_(period) {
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
        if (const int e = pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0); e != 0) {
            got_ = Scheduling::standard;
            description_ = "standard scheduling: the user-interactive quality of service was "
                           "refused (error " +
                           std::to_string(e) + ")";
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
        if (const kern_return_t k = mach_timebase_info(&base);
            k != KERN_SUCCESS || base.numer == 0 || base.denom == 0) {
            got_ = Scheduling::standard;
            description_ = "standard scheduling: the system's clock rate was not available (" +
                           std::string(mach_error_string(k)) + ")";
            return;
        }
        numer_ = base.numer;
        denom_ = base.denom;
        if (!apply_realtime())
            return;
        char text[160];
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

bool Pacer::apply_realtime() {
#if defined(__APPLE__)
    // As Core Audio sets a device's IO thread: the callback's period, and the
    // period as its deadline; the computation it may need in each is the
    // harness's own limit for a call, half the period.
    thread_time_constraint_policy_data_t policy{};
    policy.period = static_cast<uint32_t>(ticks(period_));
    policy.computation = static_cast<uint32_t>(ticks(period_ / 2));
    policy.constraint = static_cast<uint32_t>(ticks(period_));
    policy.preemptible = TRUE;
    const kern_return_t k = thread_policy_set(
        pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY,
        reinterpret_cast<thread_policy_t>(&policy), THREAD_TIME_CONSTRAINT_POLICY_COUNT);
    if (k == KERN_SUCCESS)
        return true;
    got_ = Scheduling::standard;
    description_ = "standard scheduling: the time-constraint policy was refused (" +
                   std::string(mach_error_string(k)) + ")";
#endif
    return false;
}

void Pacer::unpaced([[maybe_unused]] bool on) {
#if defined(__APPLE__)
    if (got_ != Scheduling::realtime)
        return;
    if (on) {
        thread_standard_policy_data_t policy{};
        thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_STANDARD_POLICY,
                          reinterpret_cast<thread_policy_t>(&policy), THREAD_STANDARD_POLICY_COUNT);
    } else
        apply_realtime();
#endif
}

std::uint64_t Pacer::ticks(Seconds s) const {
    return static_cast<std::uint64_t>(s.count() * 1e9 * denom_ / numer_);
}

void Pacer::until(Clock::time_point due) const {
    switch (got_) {
    case Scheduling::spin:
        break;
    case Scheduling::realtime:
#if defined(__APPLE__)
    {
        // A time-constraint thread is woken at its deadline, without the
        // slack the system may add to an ordinary thread's timer.
        const auto left = Seconds(due - Clock::now());
        if (left.count() > 0)
            mach_wait_until(mach_absolute_time() + ticks(left));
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

Probe probe(Scheduling wanted, Seconds period, Seconds length) {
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

std::string probe_table(const std::vector<Probe>& probes) {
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
