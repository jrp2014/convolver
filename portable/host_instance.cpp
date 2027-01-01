// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_instance.hpp"
#include "advice.hpp"
#include "gain_rules.hpp"
#include "host_log.hpp"
#include "output_settings.hpp"

namespace convolver {
namespace {
// A numbered line without its "Request 3: " prefix; any other line whole.
std::string_view unnumbered(std::string_view line) noexcept {
    constexpr std::string_view prefix = "Request ";
    if (!line.starts_with(prefix))
        return line;
    const auto end = line.find(": ", prefix.size());
    return end == std::string_view::npos ? line : line.substr(end + 2);
}
// A line without the load_time_sentence() it ends with (PERF-16), which
// differs each time; any other line whole.
std::string_view untimed(std::string_view line) noexcept {
    const auto at = line.rfind(load_time_start);
    return at != std::string_view::npos && line.ends_with(").") ? line.substr(0, at) : line;
}
constexpr std::chrono::seconds fault_interval{10};
} // namespace

void HostLines::queue(std::string line, bool problem, bool each) noexcept {
    if (line.empty())
        return;
    try {
        const std::lock_guard lock(lock_);
        if (!each) {
            if (line == last_ ||
                (problem && untimed(unnumbered(line)) == untimed(unnumbered(last_))))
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
    : filter(static_cast<std::size_t>(max_channels)), tag_(std::move(tag)) {}

void HostInstance::follow_host(const HostProcessor* processor) noexcept {
    followed_ = asked_.load(std::memory_order_acquire);
    const auto refused = filter.refused_slot();
    const bool moved = filter.follow(processor, settling.last_start(),
                                     held_slot(shown_of(followed_)), held_slot(slot_of(followed_)));
    if (moved || (filter.refused_slot() && filter.refused_slot() != refused))
        lines.add([&] { return slot_line(filter); }, false);
}

void HostInstance::ask_for_what_plays(const HostProcessor* processor) noexcept {
    auto asked = followed_;
    if (!asked_.compare_exchange_strong(
            asked, next_request(asked, filter.playing_number(), filter.shown_number()),
            std::memory_order_acq_rel, std::memory_order_acquire))
        while (!asked_.compare_exchange_weak(asked,
                                             next_request(asked, slot_of(asked), slot_of(asked)),
                                             std::memory_order_acq_rel, std::memory_order_acquire))
            ;
    follow_host(processor); // Nothing it asked for before is refused now.
}

HostFaultReport HostInstance::observe_faults() noexcept {
    if (!host())
        return {};
    const auto fresh = filter.observe(host()->faults());
    if (fresh.any())
        lines.add_each([&] { return fault_message(fresh); });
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
        // As for a latency change, an audio call in progress holds its
        // processor until it returns. The next call takes this offer.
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
    lines.add([&] { return started_line(filter, now, max_frames, &settings, bypassed); },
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
        lines.add([&] { return detail::advice_line(failure_message(*f)); });
}

HostInstance::Installed HostInstance::install(HostState next, const HostRequest& request,
                                              const HostLayout& now, const Restart* restart,
                                              std::unique_ptr<HostProcessor>* built,
                                              const LoudFile* loud) {
    Installed installed;
    // EDGE-4: what plays keeps its settings, its Latency among them (load()).
    const bool beside = request.beside && filter.filter();
    if (beside)
        next.settings.reset();
    // PLUG-119. Once, with the gain found for the filter being accepted.
    bool chosen_now = loud && loud->settings && loud->to_estimated &&
                      request.kind == HostRequestKind::chosen_file && !request.reloaded &&
                      !beside && !next.settings;
    const auto turn_down = [&](const FilterGains& gains,
                               HostProcessor* publishing = nullptr) noexcept {
        if (!chosen_now || installed.too_loud_db)
            return;
        installed.too_loud_db = too_loud_db(loud->settings(), gains);
        if (!installed.too_loud_db)
            return;
        if (publishing)
            publishing->bring_gain_mode(GainMode::estimate);
        loud->to_estimated();
    };
    // EDGE-20: for an aligned copy, which takes over at the gain that plays.
    auto from = request;
    if (request.kind == HostRequestKind::chosen_file && loud && loud->settings) {
        from.before = loud->settings();
        from.bypassed = loud->bypassed;
    }
    installed.check = settling.check(request.kind);
    installed.known = settling.known(now);
    // PERF-72: settings that bring another Latency while a processor plays,
    // for the configuration the request is checked against (that of the
    // processor's start), are played by a processor built for the new
    // Latency, so the filter is prepared once. Otherwise the processor
    // playing prepares it, as before.
    const auto* playing_now = host();
    const auto& started = settling.last_start();
    const auto settings = next.settings;
    const bool for_latency = restart && built && playing_now && settings && started &&
                             installed.known && *installed.known == *started &&
                             settings->latency != playing_now->latency_frames();
    // EDGE-13: so is a filter that changes the filter delay reported, which
    // the processor playing has no room for.
    const auto for_delay = [&](const HostPlayback& c) {
        return restart && built && started && !playing_now->same_filter_delay(c) &&
               suits_host(*c.filter, *started);
    };
    // PLUG-38: state or a preset holding the filter that plays keeps it and
    // its history, and the settings ramp to theirs; a project the host says
    // it is opening starts clean (HostFilter::load() decides both).
    installed.change = filter.load(
        std::move(next), installed.known,
        [&](const HostPlayback& c) {
            auto* p = host();
            if (!p)
                return;
            if (const bool delay = for_delay(c); for_latency || delay) {
                try {
                    if (restart->prepare)
                        restart->prepare();
                    auto with = c.settings.value_or(restart->settings);
                    if (!for_latency) // One that could not be built is not tried again here.
                        with.latency = p->latency_frames();
                    *built = std::make_unique<HostProcessor>(c, restart->max_frames, with,
                                                             started->inputs);
                    return;
                } catch (...) {
                    if (delay)
                        throw;
                    // Prepared below for the Latency playing; the adapter's
                    // Latency change says why the new one is not in use.
                    built->reset();
                }
            }
            // An aligned copy brings its own, which are not worked out again.
            chosen_now = chosen_now && !c.apart;
            if (c.settings) // Their mode, not a loud file's before them.
                p->drop_brought_gain_mode();
            // As HostProcessor::play(), with the mode in place before the
            // audio side can take the filter.
            if (p->keep(c)) {
                turn_down(c.gains);
                return;
            }
            auto prepared = p->prepare(c);
            turn_down(c.gains, p);
            p->publish(std::move(prepared));
        },
        from, host(), installed.check);
    // With no processor, or one kept silent as the filter does not suit it.
    if (filter.filter() && !filter.accepted().aligned)
        turn_down(filter.gains());
    turned_down_db_ = installed.too_loud_db;
    ask_for_what_plays(built && *built ? built->get() : host());
    if (built && *built) {
        // Accepted: nothing from here on can fail. As HostFilter::start()
        // starts a processor, and the fault count starts again for it.
        auto& p = **built;
        filter.give_outputs(p);
        if (installed.too_loud_db) // It was built for the mode before.
            p.set_gain_mode(GainMode::estimate);
        const auto before = timing_of(*playing_now), after = timing_of(p);
        p.set_bypass(restart->host_bypass ? restart->bypassed
                                          : installed.change.bypass.value_or(restart->bypassed));
        p.reset();
        // Faults the processor playing counted while the filter was
        // prepared are explained before the count starts again, as an
        // adapter does before its Latency change replaces that processor.
        observe_faults();
        filter.restarted();
        p.hold_fault_signal(filter.failure_shown());
        installed.restarted = true;
        lines.add([&] { return latency_changed_line(before, after); }, false);
    }
    return installed;
}

void HostInstance::log_accepted(const Installed& installed, const HostLayout& now,
                                HostRequestKind kind, const HostSettings& settings,
                                bool bypassed) noexcept {
    // A restored failed load says why it plays silence (PLUG-62).
    lines.add(
        [&] {
            return accepted_line(filter, installed.known, now, kind, installed.check,
                                 installed.change.settings.has_value(), settings, bypassed);
        },
        filter.failure().has_value() || !filter.notice().empty());
    // EDGE-4: the accepted line says it is loaded; this, when it is heard.
    if (const auto* p = host())
        lines.add([&] { return waits_line(p->waiting_frames(), p->sample_rate()); }, false);
    if (installed.too_loud_db)
        lines.add([&] { return too_loud_line(*installed.too_loud_db); }, false);
}

void HostInstance::refuse(bool bypassed) noexcept {
    filter.fail_request(host()); // Holds the fault signal to match, too.
    lines.add([&] { return rejected_line(filter, host() != nullptr, bypassed); });
}

namespace {
// Logs what `change` made of the outputs of `filter`, which `lines` belong to.
template <class Change>
auto logged_outputs(HostFilter& filter, const HostProcessor* playing, HostLines& lines,
                    const Change& change) {
    const auto before = filter.outputs();
    const auto log = [&] {
        lines.add(
            [&] {
                return detail::outputs_changed_line(before, filter.outputs(),
                                                    playing ? playing->sample_rate() : 0);
            },
            false);
    };
    if constexpr (std::is_void_v<decltype(change())>) {
        change();
        log();
    } else {
        auto refused = change();
        log(); // Nothing when it was refused.
        return refused;
    }
}
} // namespace

Advice HostInstance::set_outputs(std::vector<HostOutputSettings> settings) {
    return logged_outputs(filter, host(), lines,
                          [&] { return filter.set_outputs(std::move(settings), host()); });
}

void HostInstance::set_soloed(std::vector<std::size_t> outputs) {
    logged_outputs(filter, host(), lines, [&] { filter.set_soloed(std::move(outputs), host()); });
}

Advice HostInstance::set_never_unfiltered(bool on) {
    const auto withheld = [&] {
        const auto refused = filter.refused_slot();
        const auto* const slot = refused ? filter.numbered_slot(*refused) : nullptr;
        return slot && filter.withheld(*slot);
    };
    const bool was = withheld();
    auto refused = logged_outputs(filter, host(), lines,
                                  [&] { return filter.set_never_unfiltered(on, host()); });
    // EDGE-4: unticked, it starts no sound by itself: Filter Slot leaves the No
    // filter it was refused for what plays, as after any edit in the window.
    if (was && !withheld())
        ask_for_what_plays(host());
    return refused;
}

OutputEdited HostInstance::edit_outputs(const OutputEdit& edit) {
    if (auto why = output_edit_error(edit); !why.empty())
        return {std::move(why), false};
    if (edit.kind == OutputEdit::Kind::note_read) {
        filter.outputs_note_read();
        return {};
    }
    const auto& now = filter.outputs();
    auto next = edited(now, edit);
    if (next.soloed != now.soloed) {
        set_soloed(std::move(next.soloed)); // Never saved.
        return {};
    }
    Advice refused;
    if (next.never_unfiltered != now.never_unfiltered)
        refused = set_never_unfiltered(next.never_unfiltered.value_or(false));
    else if (next.settings != now.settings)
        refused = set_outputs(std::move(*next.settings));
    else
        return {};
    const bool changed = refused.empty();
    return {std::move(refused), changed};
}

HostInstance::Compared HostInstance::edit_comparison(const ComparisonEdit& edit,
                                                     const HostSettings& chosen, bool bypassed,
                                                     const HostLayout& now, const Restart* restart,
                                                     std::unique_ptr<HostProcessor>* built) {
    const auto known = settling.known(now);
    const auto channels = known             ? known->inputs
                          : filter.filter() ? filter.filter()->input_channels
                                            : now.inputs;
    auto next = edited(filter, edit, chosen, channels);
    Compared done;
    done.refused = std::move(next.refused);
    // Before anything is published, which then waits for the silence.
    const auto pause = [&](HostProcessor* p) {
        if (next.pause && p)
            p->pause(static_cast<std::size_t>(p->sample_rate()) / 2);
    };
    pause(host());
    // Nothing below names a filter while the user is not to know it.
    const bool hides = filter.blind() && !next.revealed;
    const auto blind = [&] {
        if (next.blind)
            filter.set_blind(*next.blind);
        else if (next.revealed)
            filter.reveal(std::move(*next.revealed));
    };
    if (!next.state) {
        blind();
        return done;
    }
    HostRequest request;
    request.kind = HostRequestKind::edited;
    request.before = chosen;
    try {
        done.installed = install(std::move(*next.state), request, now, restart, built, nullptr);
        if (built) // One built for another delay (EDGE-13) starts in the silence.
            pause(built->get());
    } catch (const std::exception& e) {
        refuse(bypassed);
        done.refused = hides ? blind_trouble(filter) : detail::advice_of(e);
        if (!hides && filter.blind())
            blind(); // Reveal always ends it.
        return done;
    }
    blind();
    if (next.pause) // A new round tells nothing of the change that began it.
        filter.count_afresh(host());
    auto settings = done.installed->change.settings.value_or(chosen);
    log_accepted(*done.installed, now, HostRequestKind::edited, settings, bypassed);
    return done;
}

void HostInstance::change_gain_mode(const HostSettings& chosen) noexcept {
    turned_down_db_.reset();
    if (auto* p = host())
        p->drop_brought_gain_mode();
    auto change = convolver::change_gain_mode(filter, chosen);
    lines.add(std::move(change.line), change.problem); // Empty (out of memory): nothing.
}

void HostInstance::change_match_loudness(const HostSettings& chosen) noexcept {
    lines.add(
        [&] { return match_loudness_line(chosen, filter.gains(), filter.filter() != nullptr); },
        false);
}

} // namespace convolver
