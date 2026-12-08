// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_instance.hpp"
#include "advice.hpp"

namespace convolver {
namespace {
// A numbered line without its "Request 3: " prefix; any other line whole.
std::string_view unnumbered(std::string_view line) noexcept {
    constexpr std::string_view prefix = "Request ";
    if (line.substr(0, prefix.size()) != prefix)
        return line;
    const auto end = line.find(": ", prefix.size());
    return end == std::string_view::npos ? line : line.substr(end + 2);
}
constexpr std::chrono::seconds fault_interval{10};
} // namespace

void HostLines::queue(std::string line, bool problem, bool each) noexcept {
    if (line.empty())
        return;
    try {
        const std::lock_guard lock(lock_);
        if (!each) {
            if (line == last_ || (problem && unnumbered(line) == unnumbered(last_)))
                return;
            lines_.emplace_back(line, problem);
            last_ = std::move(line);
            return;
        }
        for (std::size_t begin = 0; begin < line.size();) {
            auto end = line.find('\n', begin);
            if (end == std::string::npos)
                end = line.size();
            if (end > begin) {
                lines_.emplace_back(line.substr(begin, end - begin), problem);
                last_ = lines_.back().first;
            }
            begin = end + 1;
        }
    } catch (...) {
    }
}

void HostLines::forget_last() noexcept {
    try {
        const std::lock_guard lock(lock_);
        last_.clear();
    } catch (...) { // The lock failed: a repeat is left out.
    }
}

bool HostLines::empty() noexcept {
    try {
        const std::lock_guard lock(lock_);
        return lines_.empty();
    } catch (...) {
        return true;
    }
}

std::vector<HostLines::Line> HostLines::take() noexcept {
    std::vector<Line> taken;
    try {
        const std::lock_guard lock(lock_);
        taken.swap(lines_);
    } catch (...) { // The lock failed: the lines stay queued.
    }
    return taken;
}

void HostLines::write(const char* tag) noexcept {
    try {
        if (const auto hook = writing_for_tests)
            hook(0);
        const std::lock_guard writing(writing_);
        const auto lines = take();
        if (const auto hook = writing_for_tests)
            hook(1);
        for (const auto& [line, problem] : lines)
            host_log(tag, line, problem);
    } catch (...) { // The writing lock failed: the lines stay queued.
    }
}

HostInstance::HostInstance(int max_channels, std::string tag)
    : filter(max_channels), tag_(std::move(tag)) {}

HostFaultReport HostInstance::observe_faults() noexcept {
    if (!host())
        return {};
    const auto fresh = filter.observe(host()->faults());
    if (fresh.any())
        log_each([&] { return fault_message(fresh); });
    return fresh;
}

bool HostInstance::faults_due(bool only_if_due) noexcept {
    const auto now = std::chrono::steady_clock::now();
    if (only_if_due && now - faults_at_ < fault_interval)
        return false;
    faults_at_ = now;
    return true;
}

bool HostInstance::start(const HostLayout& now, std::size_t max_frames,
                         const HostSettings& settings, bool bypassed) noexcept {
    try {
        filter.choose_entry(now); // EDGE-1: a list's entry for this start first.
        // Not playing: the host does not process while it starts the instance.
        playing.offer(filter.start(now, max_frames, settings, bypassed));
    } catch (const std::exception& e) {
        fail_activation(&e);
        return false;
    } catch (...) {
        fail_activation(nullptr);
        return false;
    }
    settling.started(now);
    // What plays and why: a filter restored before the host's configuration
    // was known may not suit it.
    const auto& f = filter.failure();
    log([&] { return started_line(filter, now, max_frames, &settings, bypassed); },
        (f && f->silent) || !filter.notice().empty());
    return true;
}

void HostInstance::stop(bool wait) noexcept {
    settling.stopped(); // Binds the configuration if audio played with it.
    if (wait)
        playing.clear();
    else
        playing.offer(nullptr);
}

void HostInstance::fail_activation(const std::exception* error) noexcept {
    filter.fail_activation(error, host());
    if (const auto& f = filter.failure())
        log([&] { return detail::advice_line(failure_message(*f)); });
}

HostInstance::Installed HostInstance::install(HostState next, const HostRequest& request,
                                              const HostLayout& now) {
    Installed installed;
    installed.check = settling.check(request.kind);
    installed.known = settling.known(now);
    // PLUG-38: state or a preset holding the filter that plays keeps it and
    // its history, and the settings ramp to theirs; a project the host says
    // it is opening starts clean (HostFilter::load() decides both).
    installed.change = filter.load(
        std::move(next), installed.known,
        [this](const HostPlayback& c) {
            if (host())
                host()->play(c);
        },
        request, host(), installed.check);
    return installed;
}

void HostInstance::log_accepted(const Installed& installed, const HostLayout& now,
                                HostRequestKind kind, const HostSettings& settings,
                                bool bypassed) noexcept {
    log_again(); // A later failure is logged even if it repeats an earlier one.
    // A restored failed load says why it plays silence (PLUG-62).
    log(
        [&] {
            return accepted_line(filter, installed.known, now, kind, installed.check,
                                 installed.change.settings.has_value(), settings, bypassed);
        },
        filter.failure().has_value() || !filter.notice().empty());
}

void HostInstance::refuse(bool bypassed) noexcept {
    filter.fail_request(host()); // Holds the fault signal to match, too.
    log([&] { return rejected_line(filter, host() != nullptr, bypassed); });
}

void HostInstance::change_gain_mode(const HostSettings& chosen) noexcept {
    auto change = convolver::change_gain_mode(filter, chosen);
    log(std::move(change.line), change.problem); // Empty (out of memory): nothing.
}

} // namespace convolver
