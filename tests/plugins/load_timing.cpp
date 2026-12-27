// SPDX-License-Identifier: GPL-2.0-or-later
// The loading-responsiveness timings; see load_timing.hpp.
#include "load_timing.hpp"
#include "convolver/engine.hpp"
#include "convolver/host.hpp"
#include "test_log.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/utsname.h>
#include <time.h> // clock_gettime, gmtime_r
#endif
#if __has_include("convolver_version.hpp")
#include "convolver_version.hpp"
#endif

namespace convolver::plugin_test::load_timing {
namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using Seconds = std::chrono::duration<double>;

// The variable's value, or empty if it is unset. MSVC asks for _dupenv_s,
// which copies the value, instead of getenv.
std::string environment(const char* name) {
#ifdef _WIN32
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || !value)
        return {};
    std::string copy(value);
    std::free(value);
    return copy;
#else
    const char* value = std::getenv(name);
    return value ? value : "";
#endif
}

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
constexpr const char* build = "sanitizers";
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
constexpr const char* build = "sanitizers";
#elif defined(NDEBUG)
constexpr const char* build = nullptr;
#else
constexpr const char* build = "debug";
#endif
#elif defined(NDEBUG)
constexpr const char* build = nullptr;
#else
constexpr const char* build = "debug";
#endif

Seconds period(const Workload& w) {
    return Seconds(static_cast<double>(w.block) / w.host.sample_rate);
}

// One path per channel, input k to output k: exponentially decaying noise,
// different for each path and each seed.
Configuration long_filter(const Workload& w, std::uint32_t seed) {
    Configuration c;
    c.sample_rate = w.host.sample_rate;
    c.input_channels = w.host.inputs;
    c.output_channels = w.host.outputs;
    c.input_delays.assign(c.input_channels, 0);
    c.output_delays.assign(c.output_channels, 0);
    const auto taps = static_cast<std::size_t>(w.seconds * w.host.sample_rate);
    const double decay = -1 / (0.25 * w.host.sample_rate); // -35 dB a second.
    for (std::size_t k = 0; k < c.output_channels; ++k) {
        FilterPath p;
        p.impulse.resize(taps);
        std::uint32_t state = seed * 2654435761u + static_cast<std::uint32_t>(k) + 1;
        for (std::size_t t = 0; t < taps; ++t) {
            state = state * 1664525u + 1013904223u;
            const double noise = (static_cast<double>(state >> 8) / (1u << 24)) * 2 - 1;
            p.impulse[t] =
                static_cast<float>(0.5 * noise * std::exp(decay * static_cast<double>(t)));
        }
        p.inputs = {{k % c.input_channels, 1}};
        p.outputs = {{k, 1}};
        c.paths.push_back(std::move(p));
    }
    return c;
}

void put(std::ofstream& out, std::uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i)
        out.put(static_cast<char>((v >> (8 * i)) & 0xff));
}

// The filter as a user would pick it: a 32-bit float WAV with one channel
// per path, and a .cfg routing them (docs/use/configuration.md).
fs::path write_file(const fs::path& folder, const std::string& name, const Configuration& c) {
    const auto wav = folder / (name + ".wav"), cfg = folder / (name + ".cfg");
    const auto channels = static_cast<std::uint32_t>(c.paths.size());
    const auto frames = static_cast<std::uint32_t>(c.paths.at(0).impulse.size());
    const auto rate = static_cast<std::uint32_t>(c.sample_rate);
    const std::uint32_t data = frames * channels * 4;
    {
        std::ofstream out(wav, std::ios::binary);
        out.write("RIFF", 4);
        put(out, 36 + data, 4);
        out.write("WAVEfmt ", 8);
        put(out, 16, 4);
        put(out, 3, 2); // IEEE float.
        put(out, channels, 2);
        put(out, rate, 4);
        put(out, rate * channels * 4, 4);
        put(out, channels * 4, 2);
        put(out, 32, 2);
        out.write("data", 4);
        put(out, data, 4);
        std::vector<float> frame(channels);
        for (std::uint32_t t = 0; t < frames; ++t) {
            for (std::uint32_t k = 0; k < channels; ++k)
                frame[k] = c.paths[k].impulse[t];
            out.write(reinterpret_cast<const char*>(frame.data()),
                      static_cast<std::streamsize>(frame.size() * sizeof(float)));
        }
        if (!out)
            throw std::runtime_error("could not write " + wav.string());
    }
    std::ofstream out(cfg);
    out << c.sample_rate << ' ' << c.input_channels << ' ' << c.output_channels << " 0\n";
    for (std::size_t i = 0; i < c.input_channels; ++i)
        out << (i ? " 0" : "0");
    out << '\n';
    for (std::size_t o = 0; o < c.output_channels; ++o)
        out << (o ? " 0" : "0");
    out << '\n';
    for (std::size_t k = 0; k < c.paths.size(); ++k)
        out << wav.filename().string() << '\n'
            << k << '\n'
            << c.paths[k].inputs.at(0).channel << '\n'
            << c.paths[k].outputs.at(0).channel << '\n';
    if (!out)
        throw std::runtime_error("could not write " + cfg.string());
    return cfg;
}

// The current thread's CPU time in seconds, or -1 where it is not measured.
// Windows updates thread times only at the scheduler's tick (about 15 ms),
// too coarse for a callback.
double thread_cpu() {
#if defined(_WIN32)
    return -1;
#else
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) != 0)
        return -1;
    return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) * 1e-9;
#endif
}

// Calls the driver's process() every `block` frames of real time, as a
// host's audio device does, and records each callback (CallbackRecord). A
// callback is late when it finishes after the next one was due; the
// schedule then restarts from its end, as a device that dropped a buffer
// carries on. The records are allocated beforehand: the audio thread does not
// allocate or format, except to keep the first exception's text.
class Renderer final : public Audio {
  public:
    struct Seen {
        std::vector<CallbackRecord> callbacks;
        std::size_t dropped = 0;
        std::string error;
    };

    Renderer(lifecycle::Driver& driver, const Workload& w, audio_thread::Scheduling scheduling)
        : driver_(driver), period_(static_cast<double>(w.block) / w.host.sample_rate),
          in_(w.host.inputs, std::vector<float>(w.block)),
          out_(w.host.outputs, std::vector<float>(w.block)), block_(w.block), records_(max_records),
          scheduling_(scheduling) {
        for (std::size_t c = 0; c < in_.size(); ++c)
            in_[c] = quiet_noise(c, block_); // As a host plays.
        for (auto& v : in_)
            ins_.push_back(v.data());
        for (auto& v : out_)
            outs_.push_back(v.data());
        start_ = Clock::now();
        thread_ = std::thread([this] { loop(); });
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [&] { return started_; });
    }
    ~Renderer() override {
        stop_ = true;
        thread_.join();
    }
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Starts a new phase; returns what the previous one recorded.
    Seen take() {
        std::lock_guard lock(mutex_);
        Seen seen{{records_.begin(), records_.begin() + static_cast<std::ptrdiff_t>(used_)},
                  dropped_,
                  std::move(error_)};
        used_ = dropped_ = 0;
        error_.clear();
        return seen;
    }
    // Held by a caller whose entry point the host does not run alongside audio.
    std::mutex& gate() {
        return gate_;
    }
    void before_next(const std::function<void()>& f) override {
        std::unique_lock lock(mutex_);
        task_ = &f;
        changed_.wait(lock, [&] { return task_ == nullptr && done_ >= task_callback_; });
    }
    void wait_callbacks(std::size_t n) override {
        std::unique_lock lock(mutex_);
        const auto until = done_ + n;
        changed_.wait(lock, [&] { return done_ >= until; });
    }
    void wait_for(Seconds s) {
        wait_callbacks(static_cast<std::size_t>(std::ceil(s / period_)));
    }
    // PERF-14: plays `n` callbacks back to back, unpaced and not timed, to
    // fill the filter's input history faster than real time, then goes back
    // to the host's pace. A callback that fails is recorded in the next phase.
    void fill(std::size_t n) {
        std::unique_lock lock(mutex_);
        fill_ = n;
        changed_.wait(lock, [&] { return fill_ == 0; });
    }
    // Seconds since the run began, in the callbacks' time (PERF-16).
    double now() const {
        return at(Clock::now());
    }
    // How the audio thread waits for each callback (PERF-69), in words.
    std::string scheduling() {
        std::lock_guard lock(mutex_);
        return scheduling_text_;
    }

  private:
    // About 11 minutes of 512-frame callbacks at 48 kHz: far more than a phase.
    static constexpr std::size_t max_records = 1 << 16;

    double at(Clock::time_point t) const {
        return Seconds(t - start_).count();
    }

    // One unpaced callback of fill(); false once there are none to play.
    bool fill_one() {
        {
            std::lock_guard lock(mutex_);
            if (fill_ == 0)
                return false;
        }
        bool ok = true;
        std::string error;
        {
            std::lock_guard gate(gate_);
            try {
                ok = driver_.process(ins_, outs_, block_);
            } catch (const std::exception& e) {
                ok = false;
                error = e.what();
            } catch (...) {
                ok = false;
                error = "an exception that is not a std::exception";
            }
        }
        {
            std::lock_guard lock(mutex_);
            if (!ok) { // Untimed: recorded as on time, so it counts only as a failure.
                const auto t = at(Clock::now());
                if (used_ < records_.size())
                    records_[used_++] = {t, t, t, t, -1, false};
                else
                    ++dropped_;
                if (error_.empty())
                    error_ = std::move(error);
            }
            --fill_;
        }
        changed_.notify_all();
        return true;
    }

    void loop() {
        // PERF-69: set up on this thread, as a host's audio thread is.
        audio_thread::Pacer pacer(scheduling_, period_);
        {
            std::lock_guard lock(mutex_);
            scheduling_text_ = pacer.description();
            started_ = true;
        }
        changed_.notify_all();
        auto due = Clock::now();
        bool unpaced = false;
        while (!stop_) {
            if (fill_one()) {
                if (!unpaced) {
                    unpaced = true;
                    pacer.unpaced(true);
                }
                due = Clock::now(); // The host's pace starts again after the fill.
                continue;
            }
            if (unpaced) {
                unpaced = false;
                pacer.unpaced(false);
            }
            pacer.until(due);
            const std::function<void()>* task = nullptr;
            {
                std::lock_guard lock(mutex_);
                std::swap(task, task_);
                if (task)
                    task_callback_ = done_ + 1; // before_next returns after it.
            }
            bool ok = true;
            std::string error;
            const auto woke = Clock::now();
            Clock::time_point entered, returned;
            double cpu = -1;
            {
                std::lock_guard gate(gate_); // Held while the host holds audio back.
                entered = Clock::now();
                const double cpu_before = thread_cpu();
                try { // A failure is counted, and the run goes on.
                    if (task)
                        (*task)();
                    ok = driver_.process(ins_, outs_, block_);
                } catch (const std::exception& e) {
                    ok = false;
                    error = e.what();
                } catch (...) {
                    ok = false;
                    error = "an exception that is not a std::exception";
                }
                returned = Clock::now();
                const double cpu_after = thread_cpu();
                if (cpu_before >= 0 && cpu_after >= 0)
                    cpu = cpu_after - cpu_before;
            }
            const auto next = due + std::chrono::duration_cast<Clock::duration>(period_);
            {
                std::lock_guard lock(mutex_);
                if (used_ < records_.size())
                    records_[used_++] = {at(due), at(woke), at(entered),    at(returned),
                                         cpu,     ok,       task != nullptr};
                else
                    ++dropped_;
                if (!ok && error_.empty())
                    error_ = std::move(error);
                ++done_;
            }
            changed_.notify_all();
            due = returned > next ? returned : next;
        }
    }

    lifecycle::Driver& driver_;
    Seconds period_;
    std::vector<std::vector<float>> in_, out_;
    std::vector<const float*> ins_;
    std::vector<float*> outs_;
    std::size_t block_;
    std::vector<CallbackRecord> records_;
    std::size_t used_ = 0, dropped_ = 0;
    std::string error_;
    Clock::time_point start_;
    std::mutex mutex_, gate_;
    std::condition_variable changed_;
    const std::function<void()>* task_ = nullptr;
    std::size_t done_ = 0, task_callback_ = 0, fill_ = 0;
    audio_thread::Scheduling scheduling_;
    std::string scheduling_text_;
    bool started_ = false;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

void report(const std::string& format, const Workload& w, const std::string& entry, const Phase& p,
            const Callbacks& c, const std::string& note) {
    char time[32] = "-", line[256];
    if (p.held)
        std::snprintf(time, sizeof time, "%.1f", *p.held * 1000);
    const bool ok = p.accepted && c.failed == 0 && p.dropped == 0;
    std::snprintf(line, sizeof line,
                  "%-5s %-5s %-14s %-12s %8s %9zu %5zu %6zu %8.2f %8.2f %8.2f%s\n", format.c_str(),
                  w.name.c_str(), entry.c_str(), p.name.c_str(), time, c.count, c.late,
                  c.late_scheduling, c.worst_late * 1000, c.worst_wake * 1000,
                  c.longest_call * 1000, ok ? "" : "  REFUSED OR FAILED");
    std::cout << line;
    if (!p.error.empty())
        std::cout << "      a callback threw: " << p.error << '\n';
    if (p.dropped)
        std::cout << "      " << p.dropped << " callbacks beyond what the renderer records\n";
    if (!note.empty())
        std::cout << "      " << note << '\n';
    // PERF-16: where a load's time went, and when its filter was heard.
    if (p.held && (p.prepared || p.heard)) {
        std::string text = "      ";
        char part[128];
        if (p.prepared) {
            std::snprintf(part, sizeof part,
                          " Of the %.1f ms held, the rest (reading, decoding, logging) took "
                          "%.1f ms.",
                          *p.held * 1000, (*p.held - *p.prepared) * 1000);
            text += "plug-in:" + p.stages + part;
        }
        if (p.heard) {
            std::snprintf(part, sizeof part,
                          "%sHeard in full by %.1f ms after the call began (preparation and the "
                          "crossfade).",
                          p.prepared ? " " : "", *p.heard * 1000);
            text += part;
        }
        std::cout << text << '\n';
    }
    std::cout << std::flush;
}

std::string join(const std::vector<std::string>& v) {
    std::string text;
    for (const auto& s : v)
        text += (text.empty() ? "" : "; ") + s;
    return text;
}

// "2 late callbacks, a callback took over half its period", or empty.
std::string callbacks_text(std::size_t late, std::size_t slow) {
    std::string text;
    if (late)
        text = std::to_string(late) + (late == 1 ? " late callback" : " late callbacks");
    if (slow)
        text += (text.empty() ? "" : ", ") + std::string("a callback took over half its period");
    return text;
}
} // namespace

std::pair<std::string, std::optional<double>> stages_in(const std::string& log) {
    constexpr std::string_view start = " Preparing it took ";
    const auto at = log.rfind(start);
    if (at == std::string::npos)
        return {};
    auto end = log.find(").", at);
    if (end == std::string::npos)
        return {};
    auto sentence = log.substr(at, end + 2 - at);
    const char* number = sentence.c_str() + start.size();
    char* after = nullptr;
    const double ms = std::strtod(number, &after);
    if (after == number)
        return {sentence, std::nullopt};
    return {sentence, ms / 1000};
}

std::size_t wait_frames(const Configuration& c, int rate) {
    return std::min(configuration_tail_frames(c), 3 * static_cast<std::size_t>(rate));
}

std::size_t crossfade_frames(int rate) {
    return std::max<std::size_t>(1, (static_cast<std::size_t>(rate) * 256 + 24000) / 48000);
}

std::optional<double> heard_after(const std::vector<CallbackRecord>& callbacks, double begun,
                                  double ended, std::size_t block, std::size_t frames) {
    const auto first = std::find_if(callbacks.begin(), callbacks.end(),
                                    [&](const CallbackRecord& c) { return c.entered >= ended; });
    const auto needed =
        static_cast<std::ptrdiff_t>((frames + block - 1) / std::max<std::size_t>(1, block));
    if (block == 0 || callbacks.end() - first < needed)
        return std::nullopt;
    return (first + needed - 1)->returned - begun;
}

std::vector<float> quiet_noise(std::size_t channel, std::size_t frames) {
    std::vector<float> v(frames);
    for (std::size_t t = 0; t < frames; ++t) {
        // Signed before subtracting: unsigned arithmetic would wrap the
        // negative half to about 1.8e15.
        const auto step = static_cast<long long>((t * 7919 + channel * 104729) % 2001);
        v[t] = static_cast<float>(step - 1000) * 1e-4f;
    }
    return v;
}

std::vector<Workload> workloads(const Options& o) {
    std::vector<Workload> list;
    // jrp, 5 November 2026: 100 ms feels instant; 250 ms is where Apple's
    // tools count an application as hung. The 120 s filter's hold is
    // reported only; its callbacks are judged.
    for (const double s : {1.0, 10.0, 30.0})
        list.push_back({std::to_string(static_cast<int>(s)) + " s",
                        {48000, 2, 2},
                        s,
                        512,
                        Seconds(s > 10 ? 0.25 : 0.1)});
    if (o.long_filters)
        list.push_back({"120 s", {48000, 2, 2}, 120, 512, std::nullopt});
    if (o.small_blocks)
        for (const std::size_t block : {64U, 128U})
            list.push_back({"30 s, " + std::to_string(block) + " frames",
                            {48000, 2, 2},
                            30,
                            block,
                            Seconds(0.25)});
    return list;
}

void read_flags(Options& o, int argc, char** argv, int first) {
    for (int i = first; i < argc; ++i) {
        const std::string flag = argv[i];
        o.long_filters = o.long_filters || flag == "--long";
        o.warm = o.warm || flag == "--warm";
        o.small_blocks = o.small_blocks || flag == "--small-blocks";
        if (flag == "--standard-thread")
            o.scheduling = audio_thread::Scheduling::standard;
    }
}

bool optimised_build() {
    return build == nullptr;
}

const char* describe(Verdict v) {
    switch (v) {
    case Verdict::passed:
        return "passed";
    case Verdict::failed:
        return "FAILED";
    case Verdict::not_qualified:
        return "not qualified";
    case Verdict::reported_only:
        return "reported only";
    }
    return "?";
}

Callbacks summarise(const std::vector<CallbackRecord>& records, double period) {
    Callbacks c;
    const double half = period / 2;
    for (const auto& r : records) {
        if (r.task && !c.task_at)
            c.task_at = c.count;
        ++c.count;
        c.failed += r.ok ? 0 : 1;
        const double call = r.returned - r.entered, own = r.returned - r.woke;
        c.longest = std::max(c.longest, own);
        if (call > c.longest_call) {
            c.longest_call = call;
            c.longest_at = c.count - 1;
            c.longest_cpu = r.cpu;
        }
        c.worst_wake = std::max(c.worst_wake, r.woke - r.due);
        if (r.returned > r.due + period) {
            ++c.late;
            const double by = r.returned - (r.due + period);
            c.worst_late = std::max(c.worst_late, by);
            c.missed += static_cast<std::size_t>(std::ceil(by / period));
            // Started on time, it would have finished on time.
            if (own <= period)
                ++c.late_scheduling;
        }
        if (call > half) {
            ++c.slow;
            // Little CPU time in a slow call: blocked (on a lock, say) or
            // descheduled; the records cannot tell which (jrp's review of
            // 5f47ecb), so it is reported and still counts as the plug-in's.
            if (r.cpu >= 0 && r.cpu <= half)
                ++c.slow_off_cpu;
        }
    }
    return c;
}

// HOST-17: " (the longest call, callback 3 of 226: 2.03 ms, 1.98 ms of it
// on the CPU; the reset ran in callback 2)", so that a slow call can be
// placed: in the task's own callback, before it or after it.
namespace {
std::string longest_text(const Callbacks& c) {
    char text[200];
    std::snprintf(text, sizeof text, " (the longest call, callback %zu of %zu: %.2f ms",
                  c.longest_at + 1, c.count, c.longest_call * 1000);
    std::string s = text;
    if (c.longest_cpu >= 0) {
        std::snprintf(text, sizeof text, ", %.2f ms of it on the CPU", c.longest_cpu * 1000);
        s += text;
    }
    if (c.task_at)
        s += "; the reset ran in callback " + std::to_string(*c.task_at + 1);
    return s + ")";
}
} // namespace

Judged judge(const RunRecord& rec, const Limits& l) {
    Judged j;
    auto& r = j.run;
    r.workload = rec.workload;
    r.entry = rec.entry;
    r.attempt = rec.attempt;
    std::vector<Callbacks> seen;
    std::size_t errors = rec.saved ? 0 : 1;
    // Late callbacks in a baseline: the trailing one plays a loaded filter,
    // so that shows uncertainty rather than proving the machine alone was
    // busy (jrp, 5 November 2026); the run's timing cannot be qualified.
    bool busy = false;
    for (const auto& p : rec.phases) {
        seen.push_back(summarise(p.callbacks, l.period));
        errors += seen.back().failed + (p.accepted ? 0 : 1) + (p.dropped ? 1 : 0);
        busy = busy || (p.baseline && seen.back().late);
    }
    bool hold_judged = false, callbacks_judged = false, hold_over = false, callbacks_over = false;
    std::vector<std::string> failed, unqualified;
    for (std::size_t i = 0; i < rec.phases.size(); ++i) {
        const auto& p = rec.phases[i];
        const auto& c = seen[i];
        if (p.baseline) {
            j.notes.push_back(
                c.late ? "note: late callbacks here, so this run's timing could not be qualified"
                       : "");
            continue;
        }
        if (p.reported) {
            auto shown = callbacks_text(c.late, c.slow);
            if (c.slow)
                shown += longest_text(c);
            j.notes.push_back(shown.empty() ? ""
                                            : "reported only (no limit for playing at full "
                                              "history): " +
                                                  shown);
            continue;
        }
        std::vector<std::string> over, noisy;
        // The hold is the plug-in's own time on the caller's thread, judged
        // whatever the audio thread saw.
        const bool hold_limited = p.held && l.host_thread && l.held;
        hold_judged = hold_judged || hold_limited;
        if (hold_limited && *p.held > *l.held) {
            char text[160];
            std::snprintf(text, sizeof text, "held the host's thread %.1f ms, over %.0f ms",
                          *p.held * 1000, *l.held * 1000);
            std::string why = text;
            // PERF-16: which stage took the time.
            if (p.prepared) {
                std::snprintf(text, sizeof text,
                              " (the rest, reading, decoding and logging, %.1f ms)",
                              (*p.held - *p.prepared) * 1000);
                why += ":" + p.stages + text;
            }
            if (p.caller_cpu) {
                std::snprintf(text, sizeof text, " (caller CPU time %.1f ms)",
                              *p.caller_cpu * 1000);
                why += text;
            }
            over.push_back(std::move(why));
            hold_over = true;
        }
        if (!p.audio_held) {
            callbacks_judged = true;
            auto own = callbacks_text(c.late - c.late_scheduling, c.slow);
            if (c.slow)
                own += longest_text(c);
            if (c.slow_off_cpu)
                own += " (" + std::to_string(c.slow_off_cpu) +
                       (c.slow_off_cpu == 1 ? " slow call" : " slow calls") +
                       " mostly off the CPU: blocked or descheduled, which the records cannot "
                       "tell apart)";
            if (!own.empty() && busy)
                noisy.push_back(own + " (a baseline was late too)");
            else if (!own.empty()) {
                over.push_back(own);
                callbacks_over = true;
            }
            const auto scheduling = callbacks_text(c.late_scheduling, 0);
            if (!scheduling.empty())
                noisy.push_back(scheduling + " (the thread woke late; started on time, each "
                                             "would have finished on time)");
        }
        std::string note;
        for (const auto& v : over) {
            failed.push_back(p.name + ": " + v);
            note += (note.empty() ? "" : "; ") + v;
        }
        if (!note.empty())
            note = (l.enforce ? "OVER THE LIMIT: " : "over the limit (not enforced): ") + note;
        for (const auto& v : noisy) {
            unqualified.push_back(p.name + ": " + v);
            note += (note.empty() ? "" : "; ") + std::string("not judged: ") + v;
        }
        j.notes.push_back(note);
    }
    // Each limit separately: the hold of the host's thread, then the callbacks.
    r.hold = !hold_judged ? Verdict::reported_only : hold_over ? Verdict::failed : Verdict::passed;
    r.callbacks = !callbacks_judged      ? Verdict::reported_only
                  : callbacks_over       ? Verdict::failed
                  : !unqualified.empty() ? Verdict::not_qualified
                                         : Verdict::passed;
    r.errors = errors;
    r.error = errors != 0;
    if (r.error) {
        // A defect, not timing: judged in every build, never rerun.
        r.verdict = Verdict::failed;
        r.why = std::to_string(errors) +
                " errors (a refused load, a failed callback or the wrong filter saved)";
    } else if (!l.enforce) {
        r.verdict = r.hold = r.callbacks = Verdict::not_qualified;
        r.why = "limits not enforced in this build";
        if (!failed.empty())
            r.why += "; would fail: " + join(failed);
    } else {
        r.verdict = combine(r.hold, r.callbacks);
        r.why = join(failed);
        if (!unqualified.empty())
            r.why += (r.why.empty() ? "" : "; ") + std::string("not judged: ") + join(unqualified);
    }
    return j;
}

namespace {
// A JSON string: quotes, backslashes and control characters escaped.
std::string quoted(const std::string& s) {
    std::string out = "\"";
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 0x20) {
            char escaped[8];
            std::snprintf(escaped, sizeof escaped, "\\u%04x", c);
            out += escaped;
        } else
            out += static_cast<char>(c);
    }
    return out + "\"";
}

// Seconds to the microsecond, enough for callbacks of a few milliseconds.
std::string number(double seconds) {
    char text[32];
    std::snprintf(text, sizeof text, "%.6f", seconds);
    return text;
}

std::string compiler() {
#if defined(__clang__)
    return std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("gcc ") + __VERSION__;
#elif defined(_MSC_VER)
    return "MSVC " + std::to_string(_MSC_FULL_VER);
#else
    return "unknown";
#endif
}

std::string operating_system() {
#if defined(_WIN32)
    return "Windows";
#else
    utsname u{};
    if (uname(&u) != 0)
        return "unknown";
    return std::string(u.sysname) + " " + u.release + " " + u.machine;
#endif
}

std::string now_utc() {
    const auto t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm utc{};
#if defined(_WIN32)
    gmtime_s(&utc, &t);
#else
    gmtime_r(&t, &utc);
#endif
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%SZ", &utc);
    return text;
}

const char* overall(const Result& r) {
    return r.errors || r.failed ? "FAILED"
           : r.not_qualified    ? "NOT QUALIFIED"
           : r.passed == 0      ? "REPORTED ONLY"
                                : "PASSED";
}

// PERF-69: the qualification summary. A run that could judge no entry is
// no evidence of timing, though CTest shows it only as skipped and the CI
// job stays green, so it says so plainly; on GitHub Actions it also adds a
// warning to the run's page and a table to the job's summary.
void qualification(const std::string& format, const Result& r, const Options& o,
                   const std::array<std::vector<std::string>, 4>& entries) {
    static constexpr std::array<const char*, 4> names{"passed", "failed", "not qualified",
                                                      "reported only"};
    const auto warning = qualification_warning(r, o);
    std::cout << format << " timing qualification (PERF-69): " << r.passed << " passed, "
              << r.failed << " failed, " << r.not_qualified << " not qualified, " << r.reported_only
              << " reported only\n";
    for (std::size_t k = 0; k < names.size(); ++k)
        if (!entries[k].empty())
            std::cout << "  " << names[k] << ": " << join(entries[k]) << '\n';
    if (!o.enforce)
        std::cout << "  not judged: the limits are enforced only in an optimised build without "
                     "sanitizers, so no entry can qualify in this one\n";
    if (!warning.empty())
        std::cout << "  WARNING: " << warning
                  << ". The tables above say why each run could not be judged; the bare "
                     "scheduler lines say whether the machine alone woke the audio thread late\n";
    if (!o.github || environment("GITHUB_ACTIONS") != "true")
        return;
    // A workflow command in the output becomes an annotation on the run's
    // page wherever a step prints it: the workflows' "Load timings" step
    // prints these lines from CTest's log.
    if (!warning.empty())
        std::cout << "::warning title=" << format << " timing not qualified::" << format << ": "
                  << warning << " (see the Load timings step)\n";
    // A build that does not enforce the limits has no verdict to show.
    const auto summary = environment("GITHUB_STEP_SUMMARY");
    if (!o.enforce || summary.empty())
        return;
    std::ofstream out(summary, std::ios::app);
    out << "### " << format << " load timing: " << overall(r) << "\n\n";
    if (!warning.empty())
        out << "**Warning:** " << warning << ".\n\n";
    out << "| Verdict | Entries |\n| --- | --- |\n";
    for (std::size_t k = 0; k < names.size(); ++k)
        out << "| " << names[k] << " (" << entries[k].size() << ") | "
            << (entries[k].empty() ? "none" : join(entries[k])) << " |\n";
    if (!r.probes.empty()) {
        out << "\nBare scheduler, no plug-in: how long after due the thread woke, in ms\n\n"
               "| Waiting | Callbacks | Late | Median | 99% | Worst |\n"
               "| --- | ---: | ---: | ---: | ---: | ---: |\n";
        for (const auto& p : r.probes) {
            char line[160];
            std::snprintf(line, sizeof line, "| %s | %zu | %zu | %.3f | %.3f | %.3f |\n",
                          audio_thread::name(p.wanted), p.callbacks, p.late, p.median * 1000,
                          p.p99 * 1000, p.worst * 1000);
            out << line;
        }
    }
    out << "\nAudio thread: " << r.scheduling << "\n\n";
}
} // namespace

void write_records(std::ostream& out, const std::string& format, const Result& result,
                   const std::vector<Workload>& list, const Options& o) {
    out << "{\n  \"format\": " << quoted(format) << ",\n  \"convolver\": "
        << quoted(
#if defined(CONVOLVER_VERSION_STRING)
               CONVOLVER_VERSION_STRING
#else
               "unknown"
#endif
               )
        << ",\n  \"build\": " << quoted(build ? build : "optimised")
        << ",\n  \"limits_enforced\": " << (o.enforce ? "true" : "false")
        << ",\n  \"compiler\": " << quoted(compiler())
        << ",\n  \"fft\": " << quoted(std::string(fft_backend_name()) + " " + fft_backend_version())
        << ",\n  \"system\": " << quoted(operating_system())
        << ",\n  \"processors\": " << std::thread::hardware_concurrency()
        << ",\n  \"written\": " << quoted(now_utc())
        << ",\n  \"result\": " << quoted(overall(result))
        << ",\n  \"entries\": {\"passed\": " << result.passed << ", \"failed\": " << result.failed
        << ", \"not_qualified\": " << result.not_qualified
        << ", \"reported_only\": " << result.reported_only << "}"
        << ",\n  \"audio_thread\": " << quoted(result.scheduling) << ",\n  \"scheduler_probe\": [";
    // PERF-69: the bare scheduler probe, with every wake in seconds after due.
    for (std::size_t i = 0; i < result.probes.size(); ++i) {
        const auto& p = result.probes[i];
        out << (i ? "," : "") << "\n    {\"waiting\": " << quoted(audio_thread::name(p.wanted))
            << ", \"thread\": " << quoted(p.description) << ", \"callbacks\": " << p.callbacks
            << ", \"late\": " << p.late << ", \"median\": " << number(p.median)
            << ", \"p99\": " << number(p.p99) << ", \"worst\": " << number(p.worst)
            << ",\n     \"wakes\": [";
        for (std::size_t k = 0; k < p.wakes.size(); ++k)
            out << (k ? ", " : "") << number(p.wakes[k]);
        out << "]}";
    }
    out << (result.probes.empty() ? "]" : "\n  ]") << ",\n  \"runs\": [";
    for (std::size_t i = 0; i < result.runs.size(); ++i) {
        const auto& r = result.runs[i];
        const auto& rec = result.records.at(i);
        const auto w = std::find_if(list.begin(), list.end(), [&](const Workload& candidate) {
            return candidate.name == r.workload;
        });
        const double period =
            w == list.end() ? 0 : static_cast<double>(w->block) / w->host.sample_rate;
        out << (i ? "," : "") << "\n    {\"workload\": " << quoted(r.workload)
            << ", \"entry\": " << quoted(r.entry) << ", \"attempt\": " << r.attempt;
        if (w != list.end()) {
            out << ", \"filter_seconds\": " << w->seconds
                << ", \"sample_rate\": " << w->host.sample_rate << ", \"channels\": ["
                << w->host.inputs << ", " << w->host.outputs << "], \"block\": " << w->block
                << ", \"period\": " << number(period) << ", \"held_limit\": "
                << (w->held_limit ? number(w->held_limit->count()) : std::string("null"));
        }
        out << ", \"verdict\": " << quoted(describe(r.verdict))
            << ", \"hold\": " << quoted(describe(r.hold))
            << ", \"callbacks\": " << quoted(describe(r.callbacks)) << ", \"errors\": " << r.errors
            << ", \"why\": " << quoted(r.why) << ", \"saved\": " << (rec.saved ? "true" : "false")
            << ",\n     \"phases\": [";
        for (std::size_t k = 0; k < rec.phases.size(); ++k) {
            const auto& p = rec.phases[k];
            const auto c = summarise(p.callbacks, period);
            out << (k ? "," : "") << "\n      {\"name\": " << quoted(p.name)
                << ", \"baseline\": " << (p.baseline ? "true" : "false")
                << ", \"held\": " << (p.held ? number(*p.held) : std::string("null"))
                << ", \"caller_cpu\": "
                << (p.caller_cpu ? number(*p.caller_cpu) : std::string("null"))
                << ", \"accepted\": " << (p.accepted ? "true" : "false")
                << ", \"audio_held\": " << (p.audio_held ? "true" : "false")
                << ", \"reported\": " << (p.reported ? "true" : "false")
                << ", \"dropped\": " << p.dropped << ", \"error\": " << quoted(p.error)
                << ", \"stages\": " << quoted(p.stages)
                << ", \"prepared\": " << (p.prepared ? number(*p.prepared) : std::string("null"))
                << ", \"heard\": " << (p.heard ? number(*p.heard) : std::string("null"))
                << ",\n       \"summary\": {\"count\": " << c.count << ", \"failed\": " << c.failed
                << ", \"late\": " << c.late << ", \"late_scheduling\": " << c.late_scheduling
                << ", \"slow\": " << c.slow << ", \"slow_off_cpu\": " << c.slow_off_cpu
                << ", \"missed\": " << c.missed << ", \"worst_late\": " << number(c.worst_late)
                << ", \"worst_wake\": " << number(c.worst_wake)
                << ", \"longest\": " << number(c.longest)
                << ", \"longest_call\": " << number(c.longest_call) << "},"
                << "\n       \"callback_fields\": [\"due\", \"woke\", \"entered\", \"returned\", "
                   "\"cpu\", \"ok\"],\n       \"callbacks\": [";
            for (std::size_t n = 0; n < p.callbacks.size(); ++n) {
                const auto& cb = p.callbacks[n];
                out << (n ? ", " : "") << '[' << number(cb.due) << ", " << number(cb.woke) << ", "
                    << number(cb.entered) << ", " << number(cb.returned) << ", "
                    << (cb.cpu >= 0 ? number(cb.cpu) : std::string("null")) << ", "
                    << (cb.ok ? "true" : "false") << ']';
            }
            out << "]}";
        }
        out << "]}";
    }
    out << "\n  ]\n}\n";
}

Result run(lifecycle::Driver& driver, const std::vector<Entry>& entries,
           const std::vector<Workload>& list, const Options& o) {
    const auto format = driver.format().name;
    Result result;
    std::cout << format << " load timing ("
              << (o.enforce ? std::string(build ? build : "optimised") + " build: limits enforced"
                            : std::string(build ? build : "optimised") +
                                  " build: timings not representative, limits reported only")
              << ")\n"
              << "held: ms the calling thread was held; late: callbacks that finished after the "
                 "next was due; sched.: of those, late only because the thread woke late; worst: "
                 "ms past the next deadline at worst; wake: the latest start, "
                 "ms after due; call: ms of the longest call into the plug-in\n";
    if (!list.empty()) {
        const Seconds first_period = period(list.front());
        if (o.probe_seconds > 0) {
            // PERF-69: the same waiting with no plug-in and nothing loading,
            // on this machine just before the runs: late wakes here are the
            // machine's, whatever the plug-in does.
            std::printf("bare scheduler, no plug-in (PERF-69): empty callbacks every %.2f ms for "
                        "%.1f s in each way of waiting; late: woke after the next was due\n",
                        first_period.count() * 1000, o.probe_seconds);
            std::cout << std::flush;
            for (const auto s : audio_thread::available())
                result.probes.push_back(
                    audio_thread::probe(s, first_period, Seconds(o.probe_seconds)));
            std::cout << audio_thread::probe_table(result.probes);
            for (const auto& p : result.probes)
                if (p.wanted == o.scheduling && p.late)
                    std::cout << "note: with no plug-in at all, the thread waiting as the runs "
                                 "below do was late for "
                              << p.late << " of " << p.callbacks
                              << " callbacks, so this machine is unlikely to qualify any entry\n";
        }
        // How the renderer's thread will wait, found on a thread of its own.
        std::thread([&] {
            const audio_thread::Pacer pacer(o.scheduling, first_period);
            result.scheduling = pacer.description();
        }).join();
        std::cout << "audio thread: " << result.scheduling << '\n';
    }
    char header[256];
    std::snprintf(header, sizeof header, "%-5s %-5s %-14s %-12s %8s %9s %5s %6s %8s %8s %8s\n", "",
                  "filt.", "entry", "phase", "held ms", "callbacks", "late", "sched.", "worst",
                  "wake", "call");
    std::cout << header;
    fs::create_directories(o.work_directory);
    for (const auto& w : list) {
        Filter x, y;
        x.name = "x";
        y.name = "y";
        x.configuration = long_filter(w, 1);
        y.configuration = long_filter(w, 2);
        for (auto* f : {&x, &y}) {
            HostState s;
            s.configuration = f->configuration;
            f->state = encode_host_state(s);
            f->file = write_file(o.work_directory, format + "-" + f->name, f->configuration);
        }
        const Limits limits{period(w).count(),
                            w.held_limit ? std::optional<double>(w.held_limit->count())
                                         : std::nullopt,
                            true, o.enforce};
        for (const auto& e : entries)
            // A shared machine can stall any one run, so an entry that did not
            // pass runs again, up to o.attempts times. Every run is kept.
            for (int attempt = 1;; ++attempt) {
                RunRecord rec{w.name, e.name, attempt, {}, true};
                const auto phase = [](std::string name, bool baseline, Renderer::Seen seen) {
                    Phase p;
                    p.name = std::move(name);
                    p.baseline = baseline;
                    p.callbacks = std::move(seen.callbacks);
                    p.dropped = seen.dropped;
                    p.error = std::move(seen.error);
                    return p;
                };
                driver.create(w.host, true);
                if (!driver.start())
                    throw std::runtime_error(format + ": the instance did not start");
                {
                    Renderer audio(driver, w, o.scheduling);
                    if (const auto text = audio.scheduling(); text != result.scheduling)
                        std::cout << "      audio thread for this run: " << text << '\n';
                    const auto settle = Seconds(0.3); // Beyond any crossfade.
                    // Half a second with nothing loading before the phases and
                    // another after them: one short baseline on Windows CI was
                    // once on time by chance, between two that were not.
                    const auto baseline = Seconds(0.5);
                    audio.wait_for(settle);
                    audio.take();
                    audio.wait_for(baseline);
                    rec.phases.push_back(phase("baseline", true, audio.take()));
                    // PERF-14: the filter's whole length of input, played
                    // unpaced, so that the engine processes all of it (it
                    // skips the parts that have not heard input yet).
                    const auto history = static_cast<std::size_t>(std::ceil(
                                             w.seconds * w.host.sample_rate / double(w.block))) +
                                         2;
                    // Each filter played at full history, before it is
                    // replaced or reset: shown, not judged.
                    const auto warm = [&](const char* name) {
                        audio.fill(history);
                        audio.wait_for(baseline);
                        auto p = phase(name, false, audio.take());
                        p.reported = true;
                        rec.phases.push_back(std::move(p));
                    };
                    for (const auto* f : {&x, &y}) {
                        if (f == &y && o.warm)
                            warm("warm first");
                        Outcome outcome;
                        Seconds held{0};
                        // PERF-16: the plug-in's log lines meanwhile, and
                        // the call's start and end in the callbacks' time.
                        std::optional<test_log::LogSince> logged;
                        if (const auto log = environment("CONVOLVER_LOG"); !log.empty())
                            logged.emplace(log);
                        double begun_at = 0, ended_at = 0;
                        std::optional<double> caller_cpu;
                        const auto timed = [&] {
                            // Keep the CPU clock reads outside both wall clocks.
                            const double cpu_before = thread_cpu();
                            begun_at = audio.now();
                            const auto begun = Clock::now();
                            outcome = e.load(*f, audio);
                            held = outcome.held.value_or(Clock::now() - begun);
                            ended_at = audio.now();
                            const double cpu_after = thread_cpu();
                            if (!outcome.held && cpu_before >= 0 && cpu_after >= cpu_before)
                                caller_cpu = cpu_after - cpu_before;
                        };
                        if (e.audio_waits) {
                            std::lock_guard hold(audio.gate()); // Timed once audio has stopped.
                            timed();
                        } else
                            timed();
                        // EDGE-4: a filter waits while the one before plays,
                        // both engines at work, so the phase lasts until
                        // it is heard.
                        const auto unheard = wait_frames(f->configuration, w.host.sample_rate);
                        audio.wait_for(settle +
                                       Seconds(static_cast<double>(unheard) / w.host.sample_rate));
                        auto p = phase(f == &x ? "first load" : "replacement", false, audio.take());
                        p.held = held.count();
                        p.caller_cpu = caller_cpu;
                        p.accepted = outcome.accepted;
                        p.audio_held = e.audio_waits;
                        if (logged)
                            std::tie(p.stages, p.prepared) = stages_in(logged->text());
                        if (p.accepted && !e.audio_waits)
                            p.heard = heard_after(p.callbacks, begun_at, ended_at, w.block,
                                                  unheard + crossfade_frames(w.host.sample_rate));
                        rec.phases.push_back(std::move(p));
                    }
                    if (o.warm)
                        warm("warm second");
                    audio.before_next([&] { driver.reset(); });
                    audio.wait_for(settle);
                    auto reset = phase("reset", false, audio.take());
                    reset.audio_held = o.reset_holds_audio;
                    rec.phases.push_back(std::move(reset));
                    audio.wait_for(baseline);
                    rec.phases.push_back(phase("idle after", true, audio.take()));
                    // The filter that plays is the replacement, as saved.
                    const auto saved = driver.saved();
                    rec.saved = saved.configuration && saved.configuration->paths.at(0).impulse ==
                                                           y.configuration.paths[0].impulse;
                    if (!rec.saved)
                        std::cout << format << ": after " << e.name
                                  << " the instance does not save " << w.name << " filter y\n";
                }
                driver.stop();
                driver.destroy();
                auto entry_limits = limits;
                entry_limits.host_thread = e.host_thread;
                auto judged = judge(rec, entry_limits);
                for (std::size_t i = 0; i < rec.phases.size(); ++i)
                    report(format, w, e.name, rec.phases[i],
                           summarise(rec.phases[i].callbacks, limits.period), judged.notes[i]);
                const auto& r = judged.run;
                result.errors += r.errors;
                result.runs.push_back(r);
                result.records.push_back(std::move(rec));
                // The entry so far: run again while it has not passed.
                const auto so_far = verdict(result.runs.end() - attempt, result.runs.end());
                if (o.enforce && !r.error &&
                    (so_far == Verdict::failed || so_far == Verdict::not_qualified) &&
                    attempt < o.attempts) {
                    std::cout << "      run " << attempt << " of " << o.attempts << " "
                              << describe(r.verdict) << "; running " << e.name << " with the "
                              << w.name << " filter again\n";
                    continue;
                }
                break;
            }
        fs::remove(x.file);
        fs::remove(y.file);
        fs::remove(fs::path(x.file).replace_extension(".wav"));
        fs::remove(fs::path(y.file).replace_extension(".wav"));
    }
    // One line for each entry and filter, with every run that did not pass.
    std::cout << format << " load timing summary\n";
    // PERF-69: the entries by verdict, for the qualification summary.
    std::vector<std::string> passed, failed, not_qualified, reported_only;
    for (std::size_t i = 0; i < result.runs.size();) {
        auto j = i;
        while (j < result.runs.size() && result.runs[j].workload == result.runs[i].workload &&
               result.runs[j].entry == result.runs[i].entry)
            ++j;
        const auto v = verdict(result.runs.begin() + static_cast<std::ptrdiff_t>(i),
                               result.runs.begin() + static_cast<std::ptrdiff_t>(j));
        char line[96];
        std::snprintf(line, sizeof line, "  %-5s %-14s %s", result.runs[i].workload.c_str(),
                      result.runs[i].entry.c_str(), describe(v));
        std::cout << line << " (" << (j - i) << (j - i == 1 ? " run" : " runs");
        if (v != Verdict::passed && j - i > 1) {
            // Which run met each limit, when no run met both.
            const auto a = result.runs.begin() + static_cast<std::ptrdiff_t>(i),
                       b = result.runs.begin() + static_cast<std::ptrdiff_t>(j);
            for (const auto& [name, limit] :
                 {std::pair{"hold", &Run::hold}, std::pair{"callbacks", &Run::callbacks}})
                if (const int k = met_on(a, b, limit))
                    std::cout << "; " << name << " met on run " << k;
        }
        std::cout << ")\n";
        for (auto k = i; k < j; ++k)
            if (result.runs[k].verdict != Verdict::passed &&
                result.runs[k].verdict != Verdict::reported_only)
                std::cout << "        run " << result.runs[k].attempt << " "
                          << describe(result.runs[k].verdict) << ": " << result.runs[k].why << '\n';
        const auto entry = result.runs[i].workload + " " + result.runs[i].entry;
        switch (v) {
        case Verdict::passed:
            ++result.passed;
            if (j - i > 1)
                ++result.passed_after_failure; // Runs stop at the first pass.
            passed.push_back(entry);
            break;
        case Verdict::failed:
            ++result.failed;
            failed.push_back(entry);
            break;
        case Verdict::not_qualified:
            ++result.not_qualified;
            not_qualified.push_back(entry);
            break;
        case Verdict::reported_only:
            ++result.reported_only;
            reported_only.push_back(entry);
            break;
        }
        i = j;
    }
    qualification(format, result, o, {passed, failed, not_qualified, reported_only});
    // PERF-13: every record, with the build and machine it came from.
    const auto records = o.work_directory / (format + "-load-timing.json");
    {
        std::ofstream file(records);
        write_records(file, format, result, list, o);
        if (file)
            std::cout << "records: " << records.string() << '\n';
        else
            std::cout << "could not write the records to " << records.string() << '\n';
    }
    std::cout << format << " load timing: " << overall(result) << " (" << result.passed
              << " passed";
    if (result.passed_after_failure)
        std::cout << ", " << result.passed_after_failure << " of them after a run that did not";
    std::cout << "; " << result.failed << " failed, " << result.not_qualified << " not qualified, "
              << result.reported_only << " reported only; " << result.errors << " errors)\n";
    return result;
}

Verdict combine(Verdict hold, Verdict callbacks) {
    if (hold == Verdict::failed || callbacks == Verdict::failed)
        return Verdict::failed;
    if (hold == Verdict::not_qualified || callbacks == Verdict::not_qualified)
        return Verdict::not_qualified;
    if (hold == Verdict::reported_only && callbacks == Verdict::reported_only)
        return Verdict::reported_only;
    return Verdict::passed;
}

Verdict verdict(std::vector<Run>::const_iterator first, std::vector<Run>::const_iterator last) {
    if (std::any_of(first, last, [](const Run& r) { return r.error; }))
        return Verdict::failed;
    // A pass needs one complete qualifying run: one that met both limits
    // (or met one where the other does not apply).
    if (std::any_of(first, last, [](const Run& r) { return r.verdict == Verdict::passed; }))
        return Verdict::passed;
    // Otherwise each limit across the runs: met if one run met it.
    const auto across = [&](Verdict Run::* limit) {
        const auto any = [&](Verdict v) {
            return std::any_of(first, last, [&](const Run& r) { return r.*limit == v; });
        };
        return any(Verdict::passed)          ? Verdict::passed
               : any(Verdict::failed)        ? Verdict::failed
               : any(Verdict::not_qualified) ? Verdict::not_qualified
                                             : Verdict::reported_only;
    };
    const auto hold = across(&Run::hold), callbacks = across(&Run::callbacks);
    // Failed: a limit that no run met and one run broke with evidence, or
    // every run broke one (a stalled hold in one, late callbacks after an
    // on-time baseline in the other).
    const auto broke = [](const Run& r) {
        return r.hold == Verdict::failed || r.callbacks == Verdict::failed;
    };
    if (hold == Verdict::failed || callbacks == Verdict::failed || std::all_of(first, last, broke))
        return Verdict::failed;
    if (hold == Verdict::reported_only && callbacks == Verdict::reported_only)
        return Verdict::reported_only;
    // Each limit met in some run, or one could not be judged, but no run
    // met both: not qualified.
    return Verdict::not_qualified;
}

int met_on(std::vector<Run>::const_iterator first, std::vector<Run>::const_iterator last,
           Verdict Run::* limit) {
    const auto k =
        std::find_if(first, last, [&](const Run& r) { return r.*limit == Verdict::passed; });
    return k == last ? 0 : k->attempt;
}

std::string qualification_warning(const Result& r, const Options& o) {
    const auto judged = r.passed + r.failed + r.not_qualified;
    // A failure fails the test, which is conspicuous already.
    if (!o.enforce || r.failed || r.not_qualified == 0)
        return "";
    if (r.passed == 0)
        return "no entry qualified (" + std::to_string(r.not_qualified) +
               " not qualified), so this run is no evidence that loading keeps audio on time on "
               "this machine";
    return std::to_string(r.not_qualified) + " of " + std::to_string(judged) +
           " judged entries not qualified, so this run is no evidence of their timing on this "
           "machine";
}

int exit_code(const Result& r) {
    if (r.errors || r.failed)
        return 1;
    // Nothing judged (every entry reported only, or none ran) is not a pass.
    return r.not_qualified || r.passed == 0 ? not_qualified_exit : 0;
}
} // namespace convolver::plugin_test::load_timing
