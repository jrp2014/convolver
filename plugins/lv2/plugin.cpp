// SPDX-License-Identifier: GPL-2.0-or-later
// The LV2 adapter (LV2-1, LV2-2). One shared library serves every fixed layout
// in plugins/identities.json; each layout is its own plug-in URI with fixed
// ports (docs/archive/plans/2026-10-21-plugin-formats.md#lv2-adapter-design).
//
// Threads, as the LV2 specifications define them:
// - run(), connect_port() and the worker's work_response() are the audio
//   thread. They never lock, allocate or do I/O: run() reads the bypass and
//   settings ports and patch messages, writes the latency, status and notify
//   ports, schedules worker requests (and a fault report, DIAG-1, for work()
//   to log) and calls HostProcessor::process.
// - work() runs on the host's worker thread, or inside run() when the host
//   is free-wheeling. It takes the control lock.
// - instantiate, activate, deactivate, cleanup and the state interface's
//   restore() are never called at the same time as run() (the plug-in does not
//   declare state:threadSafeRestore). They take the control lock.
// - save() may run at the same time as run(). It takes the control lock and
//   touches no port, and nothing run() writes except atomics (freeing a
//   replaced processor reads run()'s mark in `processors`).
//
// Filters arrive two ways:
// - Through state: the encoded host state under <base>state (convolver-preset
//   writes it; save() stores it), and the filter file's path under
//   <base>filter. restore() prefers the embedded copy, falls back on the file,
//   and loads synchronously: before any audio the filter is installed
//   directly, afterwards HostProcessor crossfades.
// - Through the filter parameter: a patch:Set in run() becomes a numbered
//   request (a generation) for the worker, which loads the file, prepares the
//   filter and publishes it only if no newer request has arrived meanwhile.
//   Every request is answered, so the status port shows "loading" until the
//   newest one has been, and patch:Set on the notify port names the file
//   that plays.
//
// Settings (LV2-7, PLUG-10): run() hands the Gain and Mix ports to the
// processor on every call, as the VST3 adapter does. A processor's latency
// is fixed, so a new Latency while active asks the worker for a processor
// built with it; work() builds it under the control lock and offers it
// through `processors` (PlayingProcessor, LV2-10, as VST3 and the Audio
// Unit hand theirs over), which run() adopts at the start of its next call.
// A replaced processor is freed by a later control call once run() no
// longer holds it, and deactivate() and cleanup() wait for a run() still
// holding one, should a host overlap them. Without a worker, a new Latency plays
// from the next activation. One Latency request waits at a time, and work()
// builds the newest Latency, so automating it does not flood the worker.
//
// A bounded mitigation, not a lifetime guarantee: cleanup() waits at most
// 100 ms for the requests run() queues one at a time by itself (a Latency, a
// Gain mode (LV2-9) or a fault report). JUCE's LV2 host (pluginval, and hosts
// built on JUCE) runs queued work even after it has destroyed the instance,
// and destroys it whenever the sample rate or block size is set, so
// automating Latency or the Gain mode there could crash. A request the host
// has not worked within that time, or a file request, can still run on the
// freed instance; only the host can cancel its queue (the LV2 notes in
// docs/develop/plugin-contract.md). File requests are not waited for: they
// follow a person's choice, several can be queued, and other hosts drop
// queued work when they close a plug-in.
#include "plugin.hpp"
#include "advice.hpp"
#include "convolver/host.hpp"
#include "convolver/io.hpp"
#include "convolver_identities.hpp"
#include "decimal_text.hpp"
#include "filter_file.hpp"
#include "host_estimator.hpp"
#include "host_log.hpp"
#include "host_skipped.hpp"
#include "playing_processor.hpp"
#include "presets.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <lv2/atom/atom.h>
#include <lv2/atom/forge.h>
#include <lv2/atom/util.h>
#include <lv2/buf-size/buf-size.h>
#include <lv2/core/lv2.h>
#include <lv2/log/log.h>
#include <lv2/log/logger.h>
#include <lv2/options/options.h>
#include <lv2/patch/patch.h>
#include <lv2/state/state.h>
#include <lv2/urid/urid.h>
#include <lv2/worker/worker.h>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace convolver::lv2 {
namespace {
constexpr std::size_t max_channels = identity::max_channels;
constexpr std::size_t layout_count = identity::fixed_layouts.size();
static_assert(std::atomic<int>::is_always_lock_free && std::atomic<bool>::is_always_lock_free &&
              std::atomic<std::uint64_t>::is_always_lock_free &&
              std::atomic<double>::is_always_lock_free &&
              std::atomic<std::size_t>::is_always_lock_free &&
              std::atomic<HostProcessor*>::is_always_lock_free);

// The host latency nearest `frames` (the lower one of two as near), for a
// Latency port value that is not one of them.
std::size_t nearest_latency(float frames) noexcept {
    std::size_t best = host_latencies.front();
    for (const auto l : host_latencies)
        if (std::abs(static_cast<double>(frames) - static_cast<double>(l)) <
            std::abs(static_cast<double>(frames) - static_cast<double>(best)))
            best = l;
    return best;
}

// PLUG-89: a setting run() reads from its port and the worker applies, one
// request at a time, the newest value winning (the Latency and the Gain
// mode). While a request waits, a newer value needs none of its own: work()
// applies the newest, and one chosen after it read the value asks again once
// it has finished, as work() clears `queued` only after `settled`.
template <class T> struct WorkerSetting {
    static_assert(std::atomic<T>::is_always_lock_free);
    explicit WorkerSetting(T first) noexcept : wanted(first), settled(first) {}
    std::atomic<T> wanted;           // Last seen on its port.
    std::atomic<T> settled;          // Last applied: not asked for again unless chosen again.
    std::atomic<bool> queued{false}; // A request waits for the worker.
};

// What run() hands the worker; the host copies it. A file request's path
// follows, `length` bytes without a NUL.
enum class RequestKind : std::uint32_t {
    file = 0,      // Load a filter file (numbered from 1).
    faults = 1,    // DIAG-1: log the faults run() saw; not answered.
    latency = 2,   // LV2-7: build a processor with the newest Latency; not answered.
    gain_mode = 3, // PLUG-10: apply the newest Gain mode (Estimated's figure); not answered.
};
struct Request {
    std::uint64_t generation = 0;
    std::uint32_t length = 0;
    std::uint32_t too_long = 0; // The path was longer than max_path_bytes and is left out.
    RequestKind kind = RequestKind::file;
    std::uint32_t pad = 0;
};
enum class Outcome : std::uint32_t { installed, superseded, failed };
// What work() hands back to work_response(). The installed filter's path
// follows, `length` bytes without a NUL (empty when it came from state).
struct Response {
    std::uint64_t generation = 0; // The request answered.
    std::uint64_t installed = 0;  // The generation of the filter that plays.
    std::uint32_t length = 0;
    Outcome outcome = Outcome::failed;
};

struct Uris {
    LV2_URID state_key = 0, filter_key = 0, chunk = 0, path = 0, string = 0, urid = 0;
    LV2_URID patch_set = 0, patch_get = 0, patch_property = 0, patch_value = 0;
};

// DIAG-30: each instance is numbered in the host's log, as the other
// formats number theirs in the Convolver log ("VST3 #2", "Audio Unit #2").
std::atomic<unsigned> lv2_instances{0};

struct Instance {
    // "LV2 #2", made when the host instantiates the plug-in.
    std::string name = "LV2 #" + std::to_string(++lv2_instances);
    HostLayout layout;
    std::size_t max_block = default_max_block;
    Uris uris;
    LV2_Log_Logger logger{};
    LV2_Atom_Forge forge{};
    const LV2_Worker_Schedule* schedule = nullptr; // Absent: the host has no worker.
    // Ports, as connected by the host (audio thread only).
    const float* enabled = nullptr;
    float* latency = nullptr;
    float* status = nullptr;
    const float* gain_in = nullptr;      // LV2-7: decibels.
    const float* mix_in = nullptr;       // Percent.
    const float* latency_in = nullptr;   // Frames.
    const float* gain_mode_in = nullptr; // PLUG-10: a GainMode.
    std::array<const float*, max_channels> in{};
    std::array<float*, max_channels> out{};
    const LV2_Atom_Sequence* control_in = nullptr;
    LV2_Atom_Sequence* notify_out = nullptr;

    // Control side, under `control`.
    std::mutex control;
    HostFilter filter{max_channels};
    // LV2-10: the processors run() plays. The newest exists while active,
    // and control calls use it (host()); after a new Latency it may not play
    // yet (run() has not adopted it). One reader: run().
    PlayingProcessor<HostProcessor, 1> processors;
    // The filter that plays: the request that installed it and its file
    // (empty when it came from state alone). Generations only increase.
    std::uint64_t installed = 0;
    std::string installed_path;
    std::uint64_t handled = 0; // The newest request whose outcome is recorded.
    void* pause_context = nullptr;
    void (*pause)(void*, WorkerPoint) = nullptr;

    // Shared between the audio and control sides.
    std::atomic<int> shown{static_cast<int>(Status::no_filter)}; // Status of the record.
    std::atomic<bool> bypass{false}; // Last seen on the enabled port; applied at activation.
    // LV2-7: the settings last seen on their ports, which a new processor
    // starts with. The latency is the chosen one, which may not play yet.
    std::atomic<double> gain_db{0}, mix{1};
    // LV2-7: the Latency, which may not play yet. The settled value is the
    // one the newest processor was built with, or last failed to be.
    WorkerSetting<std::size_t> latency_setting{default_host_latency};
    // PLUG-10: the Gain mode, which run() plays as it is wanted; the settled
    // value is the mode the control side last applied (found Estimated's
    // figure for, and logged).
    WorkerSetting<GainMode> gain_mode_setting{GainMode::set};
    // work() calls in progress, which cleanup() waits for before the
    // instance goes (LV2-9): file requests, unlike the requests above, can
    // queue several at a time, so no flag says when they are done.
    std::atomic<int> working{0};
    // The newest request: run() (patch:Set) and restore() count it.
    std::atomic<std::uint64_t> requested{0};
    // A request run() could not hand to the worker, for the next control
    // call to record: its generation times two, plus one without a worker.
    std::atomic<std::uint64_t> dropped{0};
    // Set at cleanup, under the control lock: later answers do nothing, and
    // work() and the estimate return at once (LV2-9: JUCE's host still works
    // what it queued). Read without the lock only by work_response(), which
    // runs on the audio thread (PLUG-89: one flag where there were two).
    std::atomic<bool> stopping{false};
    // True while the processor plays what an instance without a filter plays
    // (identity for equal counts), so a first load that run() refuses must
    // mute it at once (HostProcessor::mute) rather than wait for the next
    // control call. Set at activation and after a successful restore, and
    // cleared before the worker publishes a filter, so run() never mutes a
    // filter it has already started playing. It can be left true only while
    // silence plays (a failed first load), where muting changes nothing.
    std::atomic<bool> unfiltered{true};
    // DIAG-1: whether a fault report is queued. The baseline Fault is
    // measured from is the processor's (HostProcessor::clear_faults(), which
    // HostFilter::load calls on an accepted load; a new processor starts at 0).
    std::atomic<bool> fault_report_queued{false};
    // The fault total the last report covers: set by run() when it schedules
    // one and by work() when it has logged, never both at once (one report at
    // a time); reset with the processor.
    std::atomic<std::uint64_t> faults_reported{0};
    // ROBUST-17: blocks run() played with no processor, writing silence:
    // before activation, after deactivation, or when activation could not
    // build even the unfiltered processor. No fault counts them, so they are
    // counted here (run()) and logged by the next control call (log_faults(),
    // under `control`).
    detail::SkippedCalls<1> skipped;

    // Audio side: run() and work_response(), and restore(), which never
    // runs at the same time as them.
    // What run() plays, adopted from `processors`: set only inside run(),
    // which holds it, and cleared before run() returns, as a control call
    // may free it then.
    HostProcessor* playing = nullptr;
    std::uint64_t played = 0;       // Its HostProcessor::serial(), 0 for none.
    std::uint64_t answered = 0;     // The newest request answered.
    std::uint64_t refused_here = 0; // A request run() answered itself with "load failed".
    std::uint64_t reported = 0;     // The installed generation the notify port last named.
    std::array<char, max_path_bytes> reported_path{};
    std::size_t reported_length = 0;
    bool notify = false; // Send patch:Set with the reported path at the end of run().
    // run() muted the processor for a first load it refused, so a processor
    // it takes later must be muted too while nothing is installed.
    bool refused_mute = false;
    // PLUG-74: Estimated's noise estimate, found on a thread of its own
    // rather than in restore() (work() finds it in place: EstimatesInPlace;
    // activate() waits for it). Stopped at
    // cleanup() before the instance goes; declared after everything
    // estimate_ready() uses, so it would go first anyway.
    HostEstimator estimator{[this](const HostEstimateFound& found, const std::string& why) {
        estimate_ready(found, why);
    }};

    HostSettings settings() const noexcept {
        HostSettings s;
        s.gain_db = gain_db.load(std::memory_order_relaxed);
        s.mix = mix.load(std::memory_order_relaxed);
        s.latency = latency_setting.wanted.load(std::memory_order_relaxed);
        s.gain_mode = gain_mode_setting.wanted.load(std::memory_order_relaxed);
        return s;
    }
    // Control side: the newest processor, null while inactive.
    HostProcessor* host() const noexcept {
        return processors.newest();
    }
    // Control side: frees the processors run() no longer holds.
    void retire() noexcept {
        processors.reclaim();
    }
    // Control side: makes `next` the newest processor, which run() adopts
    // at its next call.
    void stage(std::unique_ptr<HostProcessor> next) noexcept {
        processors.offer(std::move(next));
    }
    // Deactivation and cleanup, when LV2 forbids run() (if a host runs it
    // anyway, the call it is in is waited for): no processor is offered or
    // kept any more.
    void drop_processors() noexcept {
        processors.clear();
        playing = nullptr;
        played = 0;
    }
    // PLUG-39 step 4: the record's status in the shared order, mapped to the
    // port's values (port_status(), which shows Mismatch as Load failed).
    // LV2 always knows its rate and ports, and its host owns bypass, which
    // the port does not show.
    void update_status() noexcept {
        shown.store(static_cast<int>(port_status(host_status_value(filter, true))),
                    std::memory_order_relaxed);
    }
    // DIAG-1, control side: explains faults the processor counted that no
    // earlier call explained.
    // Returns the processor's fault total it explained up to.
    std::uint64_t log_faults() noexcept {
        log_skipped(false);
        const auto* const newest = host();
        if (!newest)
            return 0;
        const auto totals = newest->faults();
        try {
            if (const auto fresh = filter.observe(totals); fresh.any())
                log_error(fault_message(fresh));
        } catch (...) { // Out of memory for the message: the status port still shows it.
        }
        return totals.total();
    }
    // ROBUST-17, control side: the blocks run() played with no processor
    // that skipped.take() says are due (`now`, at activation, deactivation
    // and cleanup: every one not yet logged).
    void log_skipped(bool now) noexcept {
        if (const auto n = skipped.take(now)[0]) {
            try {
                log_error(detail::not_running_line(n, true));
            } catch (...) { // Out of memory for the line: the count moves on.
            }
        }
    }
    // Why the newest request failed, or the saved failure it restored.
    void log_rejection() noexcept {
        try {
            if (filter.rejection())
                log_error(rejected_line(filter, host() != nullptr,
                                        bypass.load(std::memory_order_relaxed)));
        } catch (...) { // Out of memory for the line: the status port still shows it.
        }
    }
    // PLUG-84: restored state kept although it does not suit this
    // instance's fixed rate or ports: what was loaded, why it is silent,
    // and that the session keeps it.
    void log_kept() noexcept {
        try {
            log_error(accepted_line(filter, layout, layout, HostRequestKind::restore,
                                    HostLoadCheck::refuse_mismatch, false, settings(),
                                    bypass.load(std::memory_order_relaxed)) +
                      " Convolver keeps it and saves it with the session, which plays it when "
                      "opened at the rate and with the channels it was made for.");
        } catch (...) {
        }
    }
    // Never throws, so a line that cannot be built (out of memory) never
    // interrupts the state change it explains; the line is then dropped.
    // A change that is not a problem (LV2-7: a new Latency plays).
    void log_note(const std::string& message) noexcept {
        try {
            lv2_log_note(&logger, "Convolver %s: %s\n", name.c_str(), message.c_str());
        } catch (...) {
        }
    }
    // EDGE-1: the entry of a list kept whole that this instance's layout
    // plays is named, with the inputs it ignores, as the other formats' logs
    // name it at each start (jrp: the choice must be clear to the user).
    // Best effort: out of memory drops it.
    void note_list_entry() noexcept {
        if (!filter.list_entry() || filter.kept_unsuited())
            return;
        try {
            log_note(loaded_line(filter, std::optional<HostLayout>(layout)));
        } catch (...) {
        }
    }
    void log_error(const std::string& message) noexcept {
        // Without the host's log feature this prints to stderr, which is
        // also where LV2 hosts send a plug-in's unlogged diagnostics. One
        // line per event (DIAG-2).
        try {
            lv2_log_error(&logger, "Convolver %s: %s\n", name.c_str(),
                          detail::advice_line(Advice{message}).c_str());
        } catch (...) {
        }
    }
    // PLUG-74, under the lock: starts `estimator`'s search for the estimate
    // the accepted filter wants in Estimated, if any; says why it could not
    // be found when no thread could start and finding it in place failed.
    void search_estimate() noexcept {
        const auto why = convolver::search_estimate(estimator, filter, [this] { return host(); });
        if (!why.empty())
            try {
                log_error(estimate_not_found_line(why));
            } catch (...) {
            }
    }
    // PLUG-74, on `estimator`'s thread: the estimate it found for the filter
    // `found` names (or why not), given to the newest processor in place if
    // that filter still waits for it in Estimated, and logged.
    void estimate_ready(const HostEstimateFound& found, const std::string& why) noexcept {
        try {
            const std::lock_guard lock(control);
            if (stopping.load(std::memory_order_relaxed))
                return;
            const auto change = convolver::estimate_ready(filter, settings(), found, why,
                                                          [this] { return host(); });
            if (change.line.empty())
                return;
            update_status();
            if (change.problem)
                log_error(change.line);
            else
                log_note(change.line);
        } catch (...) { // The lock failed: the next Gain-mode choice searches again.
        }
    }
    // ROBUST-7: a request that failed before its failure could be recorded
    // (memory ran out building the message) still fails a first load, which
    // plays silence rather than the unfiltered input.
    void fail_unrecorded() noexcept {
        filter.fail_request(host());
        update_status();
    }
    // Records a request run() could not hand to the worker, unless a newer
    // one has been recorded since. Control side, under the lock.
    void record_dropped() noexcept {
        const auto d = dropped.exchange(0, std::memory_order_acq_rel);
        const auto generation = d >> 1;
        if (!d || generation <= handled)
            return;
        handled = generation;
        try { // The message needs memory: a first load fails all the same (ROBUST-7).
            filter.reject(
                HostFailureKind::filter_file,
                (d & 1) != 0
                    ? Advice{"this host gives Convolver no worker thread, so it cannot load "
                             "a filter file",
                             "Loading a filter file needs the LV2 worker extension.",
                             "Load a preset or a saved session instead, or use a host that "
                             "supports the worker.",
                             {}}
                    : Advice{"the host could not start loading the filter file",
                             "Its worker queue was full.",
                             "Choose the file again.",
                             {}},
                {HostFilterSource::file, "", generation});
        } catch (...) { // Out of memory for the message: failed all the same, below.
        }
        filter.fail_request(host()); // A failed first load plays silence.
        update_status();
        log_rejection();
    }
    // The installed filter's path, for the notify port. Audio side, or
    // restore().
    void report(std::uint64_t generation, const char* path, std::size_t length) {
        if (generation <= reported)
            return;
        reported = generation;
        reported_length = std::min(length, max_path_bytes);
        std::memcpy(reported_path.data(), path, reported_length);
        notify = true;
    }
};

// URIs live as long as the library: lv2_descriptor hands out pointers to them.
struct Descriptors {
    std::array<std::string, layout_count> uris;
    std::array<LV2_Descriptor, layout_count> list{};
};
const Descriptors& descriptors();

std::size_t layout_index(const LV2_Descriptor* d) {
    const auto& all = descriptors().list;
    for (std::size_t i = 0; i < all.size(); ++i)
        if (&all[i] == d || std::strcmp(all[i].URI, d->URI) == 0)
            return i;
    return all.size();
}

const void* feature(const LV2_Feature* const* features, const char* uri) {
    for (auto f = features; f && *f; ++f)
        if (std::strcmp((*f)->URI, uri) == 0)
            return (*f)->data;
    return nullptr;
}

LV2_Handle instantiate(const LV2_Descriptor* descriptor, double rate, const char*,
                       const LV2_Feature* const* features) {
    const auto index = layout_index(descriptor);
    auto* map = static_cast<LV2_URID_Map*>(const_cast<void*>(feature(features, LV2_URID__map)));
    // DIAG-1: a refused instance says why in the host's log (or on standard
    // error without one); the host itself only learns that it failed.
    const auto refuse = [&](const char* why) -> LV2_Handle {
        LV2_Log_Logger logger{};
        lv2_log_logger_init(
            &logger, map,
            static_cast<LV2_Log_Log*>(const_cast<void*>(feature(features, LV2_LOG__log))));
        // PLUG-55: the rate with a decimal point whatever the host's locale.
        lv2_log_error(&logger, "Convolver: Refused to start an instance at %s Hz: %s\n",
                      convolver::detail::general_text(rate, 6).c_str(), why);
        return nullptr;
    };
    if (index == layout_count)
        return refuse("the host asked for a plug-in this library does not hold.");
    if (!map)
        return refuse("the host does not provide the urid:map feature, which Convolver needs.");
    static_assert(max_sample_rate == 768000, "the message below names the limit");
    if (!std::isfinite(rate) || rate < 1 || rate > max_sample_rate || std::floor(rate) != rate)
        return refuse("the sample rate must be a whole number of hertz from 1 to 768000 Hz.");
    try {
        auto p = std::make_unique<Instance>();
        p->filter.find_estimates_later(true); // PLUG-74: p->estimator finds them.
        const auto& layout = identity::fixed_layouts[index];
        p->layout = {static_cast<int>(rate), static_cast<std::size_t>(layout.inputs),
                     static_cast<std::size_t>(layout.outputs)};
        const auto id = [&](const char* uri) { return map->map(map->handle, uri); };
        auto& u = p->uris;
        u.state_key = id(presets::lv2_state_uri().c_str());
        u.filter_key = id((std::string(identity::lv2_base_uri) + filter_suffix).c_str());
        u.chunk = id(LV2_ATOM__Chunk);
        u.path = id(LV2_ATOM__Path);
        u.string = id(LV2_ATOM__String);
        u.urid = id(LV2_ATOM__URID);
        u.patch_set = id(LV2_PATCH__Set);
        u.patch_get = id(LV2_PATCH__Get);
        u.patch_property = id(LV2_PATCH__property);
        u.patch_value = id(LV2_PATCH__value);
        lv2_atom_forge_init(&p->forge, map);
        lv2_log_logger_init(
            &p->logger, map,
            static_cast<LV2_Log_Log*>(const_cast<void*>(feature(features, LV2_LOG__log))));
        p->schedule =
            static_cast<const LV2_Worker_Schedule*>(feature(features, LV2_WORKER__schedule));
        const auto max_length = id(LV2_BUF_SIZE__maxBlockLength);
        const auto atom_int = id(LV2_ATOM__Int);
        const auto atom_long = id(LV2_ATOM__Long);
        for (auto o =
                 static_cast<const LV2_Options_Option*>(feature(features, LV2_OPTIONS__options));
             o && o->key; ++o) {
            if (o->key != max_length || !o->value)
                continue;
            // ROBUST-14: copied, as nothing requires the host to align the value.
            long long frames = 0;
            if (o->type == atom_int && o->size == sizeof(std::int32_t)) {
                std::int32_t value = 0;
                std::memcpy(&value, o->value, sizeof value);
                frames = value;
            } else if (o->type == atom_long && o->size == sizeof(std::int64_t)) {
                std::int64_t value = 0;
                std::memcpy(&value, o->value, sizeof value);
                frames = value;
            }
            if (frames > 0)
                p->max_block =
                    static_cast<std::size_t>(std::min<long long>(frames, largest_max_block));
        }
        return p.release();
    } catch (...) {
        return refuse("there was not enough memory.");
    }
}

void connect_port(LV2_Handle handle, std::uint32_t port, void* data) {
    auto& p = *static_cast<Instance*>(handle);
    const auto ni = p.layout.inputs, no = p.layout.outputs;
    if (port == enabled_port)
        p.enabled = static_cast<const float*>(data);
    else if (port == latency_port)
        p.latency = static_cast<float*>(data);
    else if (port == status_port)
        p.status = static_cast<float*>(data);
    else if (port >= first_audio_port && port < first_audio_port + ni)
        p.in[port - first_audio_port] = static_cast<const float*>(data);
    else if (port >= first_audio_port + ni && port < first_audio_port + ni + no)
        p.out[port - first_audio_port - ni] = static_cast<float*>(data);
    else if (port == control_port(ni, no))
        p.control_in = static_cast<const LV2_Atom_Sequence*>(data);
    else if (port == notify_port(ni, no))
        p.notify_out = static_cast<LV2_Atom_Sequence*>(data);
    else if (port == gain_port(ni, no))
        p.gain_in = static_cast<const float*>(data);
    else if (port == mix_port(ni, no))
        p.mix_in = static_cast<const float*>(data);
    else if (port == latency_frames_port(ni, no))
        p.latency_in = static_cast<const float*>(data);
    else if (port == gain_mode_port(ni, no))
        p.gain_mode_in = static_cast<const float*>(data);
}

// LV2-7: the settings ports' values, kept for the next processor. Called by
// run() and by activate() (connect_port() may come before activate(), and a
// host that restores a session sets the values before it runs).
void read_settings(Instance& p) noexcept {
    if (p.gain_in && std::isfinite(*p.gain_in))
        p.gain_db.store(std::clamp(static_cast<double>(*p.gain_in), min_gain_db, max_gain_db),
                        std::memory_order_relaxed);
    if (p.mix_in && std::isfinite(*p.mix_in))
        p.mix.store(std::clamp(static_cast<double>(*p.mix_in), 0.0, 100.0) / 100,
                    std::memory_order_relaxed);
    if (p.latency_in && std::isfinite(*p.latency_in))
        p.latency_setting.wanted.store(nearest_latency(*p.latency_in), std::memory_order_relaxed);
    if (p.gain_mode_in && std::isfinite(*p.gain_mode_in)) {
        const auto last = static_cast<float>(gain_mode_count - 1);
        p.gain_mode_setting.wanted.store(static_cast<GainMode>(static_cast<int>(
                                             std::clamp(std::round(*p.gain_mode_in), 0.f, last))),
                                         std::memory_order_relaxed);
    }
}

// `error` is null when something other than a std::exception was thrown.
void record_activation_failure(Instance& p, const std::exception* error) noexcept {
    p.filter.fail_activation(error); // Recorded even out of memory (ROBUST-9).
}

void pause_at(const Instance& p, WorkerPoint point) noexcept;

// PLUG-10, under the control lock: applies the newest Gain mode. Estimated
// finds the filter's figure if it has none (HostFilter::estimate, which
// filters noise for a long filter) and, while active, gives it to the playing
// filter in place, which keeps its history: run(), which plays the port's
// mode, ramps to it. Returns the line that says so when the mode changed,
// empty otherwise; the caller logs it (log_gain_mode()), then starts the
// search for an estimate still wanted (Instance::search_estimate()). Never
// throws.
GainModeChange choose_gain_mode(Instance& p) noexcept {
    const auto mode = p.gain_mode_setting.wanted.load(std::memory_order_relaxed);
    const bool estimate = mode == GainMode::estimate;
    const bool changed =
        p.gain_mode_setting.settled.exchange(mode, std::memory_order_relaxed) != mode;
    if (!changed && p.filter.estimating() == estimate)
        return {};
    // DIAG-10 (jrp, 21 November 2026): the status port stays at Active while
    // the estimate is found, as the filter plays on; the log says what is
    // happening, as the other formats' Status text does. Only while a
    // processor plays (not in activate(), which finds it before building
    // one) and when there is an estimate to look for.
    if (estimate && p.host() && p.filter.filter() && !p.filter.gains().estimate_db &&
        !p.filter.gains().estimate_failed) {
        try { // Best effort: out of memory for the line changes nothing else.
            p.log_note("Finding the filter's estimate for Estimated; the filter plays at "
                       "the Clip-safe gain until it is found.");
        } catch (...) {
        }
        pause_at(p, WorkerPoint::estimating);
    }
    auto chosen = p.settings();
    chosen.gain_mode = mode;
    // PLUG-64: the same change in every format.
    auto change = change_gain_mode(p.filter, chosen, [&p] { return p.host(); });
    p.update_status();
    return change;
}

void log_gain_mode(Instance& p, const GainModeChange& change) noexcept {
    if (change.line.empty()) // Out of memory for the line changes nothing else.
        return;
    if (change.problem)
        p.log_error(change.line);
    else
        p.log_note(change.line);
}

// PLUG-10, under the control lock, while active: applies the newest Gain
// mode (choose_gain_mode()) and logs it when it changed. Never throws.
void apply_gain_mode(Instance& p) noexcept {
    log_gain_mode(p, choose_gain_mode(p));
    p.search_estimate(); // PLUG-74: work() found it in place.
}

// DIAG-23, in activate(): the newest Gain mode, with Estimated's estimate
// waited for (PLUG-74: from the figure cache, or the search a restore or
// this call started, which finish_estimate() waits for, so a render never
// depends on its timing), and a line that names the figure the activation
// plays from its first frame. Logged only after the wait: an estimate
// found then plays from the first frame, so a line built before it would
// say Clip-safe's figure plays, which nothing ever does; and an estimate
// waited for without a change of mode is said too, as estimate_ready()
// would have said it had it come first. Never throws.
void activate_gain_mode(Instance& p) noexcept {
    auto change = choose_gain_mode(p);
    const auto awaited = [&p] {
        return p.filter.estimating() && p.filter.filter() && !p.filter.gains().estimate_db;
    };
    const bool waits = awaited();
    p.search_estimate();
    finish_estimate(p.estimator, p.filter);
    if (waits && !awaited()) {
        try { // Best effort: out of memory for the line changes nothing else.
            auto chosen = p.settings();
            chosen.gain_mode = p.gain_mode_setting.settled.load(std::memory_order_relaxed);
            const auto& gains = p.filter.gains();
            change.problem = !applied_gain_db(chosen, gains);
            change.line =
                change.line.empty()
                    ? "The filter's estimate is ready: " + gain_words(chosen, &gains) + "."
                    : gain_mode_line(chosen, gains, true);
        } catch (...) {
            change = {};
        }
    }
    log_gain_mode(p, change);
}

void activate_locked(Instance& p) {
    p.record_dropped();
    p.log_skipped(true); // ROBUST-17: all of them, at each start and stop.
    p.log_faults();      // Before the processor that counted them goes.
    p.drop_processors();
    read_settings(p);
    const auto settings = p.settings();
    // PLUG-10: Estimated's figure before the processor is built, so a restored
    // session plays it from the first frame (activate() is not real-time).
    activate_gain_mode(p);
    std::unique_ptr<HostProcessor> next;
    try {
        // A fresh processor: the filter plays from the first frame, its tail
        // and history start afresh, and LV2's activate() is also its reset.
        next = p.filter.start(p.layout, p.max_block, settings,
                              p.bypass.load(std::memory_order_relaxed));
    } catch (const std::exception& e) {
        record_activation_failure(p, &e);
    } catch (...) {
        record_activation_failure(p, nullptr);
    }
    if (!next) {
        try {
            // LV2's activate() cannot fail, so the host runs it anyway: nothing
            // plays, not even a dry signal, as host_status() says of a filter
            // that could not be started (the other formats refuse the start).
            next = std::make_unique<HostProcessor>(unfiltered_playback(p.layout, true, false),
                                                   p.max_block, settings, p.layout.inputs);
            next->set_bypass(p.bypass.load(std::memory_order_relaxed));
            next->reset(); // Fully bypassed or silent, without a ramp.
        } catch (...) {
        }
        try { // The line needs memory (ROBUST-7).
            if (const auto& f = p.filter.failure())
                p.log_error(detail::advice_line(failure_message(*f)));
        } catch (...) {
        }
    }
    p.stage(std::move(next));
    // run() never runs during activate(), so the audio side is ours here:
    // run() plays this processor from its first call, as one it has adopted
    // already rather than one built for a new Latency.
    p.played = p.host() ? p.host()->serial() : 0;
    p.refused_mute = false;
    // Not asked for again unless chosen again, even if it could not be built.
    p.latency_setting.settled.store(settings.latency, std::memory_order_relaxed);
    p.unfiltered.store(!p.filter.filter(), std::memory_order_release);
    // A report the host dropped (some flush queued work on deactivation)
    // must not block later ones.
    p.fault_report_queued.store(false, std::memory_order_release);
    p.latency_setting.queued.store(false, std::memory_order_release);
    p.gain_mode_setting.queued.store(false, std::memory_order_release);
    p.faults_reported.store(0, std::memory_order_relaxed);
    p.update_status();
}

// No exception may leave a callback into C host code; the catch-all handlers
// below cover allocation failures while building messages.
void activate(LV2_Handle handle) {
    auto& p = *static_cast<Instance*>(handle);
    try {
        std::lock_guard lock(p.control);
        activate_locked(p);
    } catch (...) {
    }
}

// --- Loading a filter file ------------------------------------------------------

// noexcept: at latency_built it runs between start() and stage(), where
// nothing may fail (ROBUST-8); the tests' hooks only wait.
void pause_at(const Instance& p, WorkerPoint point) noexcept {
    if (p.pause)
        p.pause(p.pause_context, point);
}

// work()'s part under the lock: the three steps of the plan's "stale requests".
// `damaged`: the host passed a request whose length does not match.
Outcome load_request(Instance& p, const Request& r, const std::string& path, bool damaged) {
    const auto newest = [&] { return p.requested.load(std::memory_order_acquire); };
    if (r.generation < newest())
        return Outcome::superseded; // Rapid loads coalesce to the newest.
    HostRequest request{HostFilterSource::file, path, r.generation};
    request.kind = HostRequestKind::chosen_file;
    // Copied before anything is published, so recording what plays below
    // cannot run out of memory. Running out here, like the copy above, fails
    // the request in work() (ROBUST-7).
    std::string kept_path = path;
    p.log_faults(); // Explained under the filter that played; a load clears them.
    const auto failed = [&] {
        p.handled = std::max(p.handled, r.generation);
        p.filter.fail_request(p.host());
        p.update_status();
        p.log_rejection();
        return Outcome::failed;
    };
    if (damaged) {
        p.filter.reject(HostFailureKind::filter_file,
                        Advice{"the host damaged the filter request on its way to "
                               "Convolver's worker thread",
                               {},
                               "Choose the file again; if this repeats, report it "
                               "to the host's developers.",
                               {}},
                        request);
        return failed();
    }
    if (r.too_long) {
        p.filter.reject(HostFailureKind::filter_file,
                        Advice{"the filter file's path is longer than " +
                                   std::to_string(max_path_bytes) + " bytes",
                               {},
                               "Move the file to a folder with a shorter path.",
                               {}},
                        request);
        return failed();
    }
    // The step convolver-preset uses, for this instance's rate and channels
    // (a list chooses its entry as in the CLI; PLUG-9).
    FilterFileFailure why;
    auto next = read_filter_file(path, p.layout, detail::libsndfile_files(), why);
    pause_at(p, WorkerPoint::read);
    // 1. Already overtaken: stop before recording a failure or FFT planning.
    if (r.generation < newest())
        return Outcome::superseded;
    if (!next) {
        p.filter.reject(why.kind, std::move(why.message), request, why.filter());
        return failed();
    }
    try {
        p.filter.load(
            std::move(*next), p.layout,
            [&](const HostPlayback& c) {
                if (!p.host()) { // Inactive: the next activation installs it.
                    if (r.generation != newest())
                        throw SupersededRequest();
                    return;
                }
                const auto prepare = [&] {
                    try {
                        return p.host()->prepare(c);
                    } catch (...) { // Out of memory: no failure for an overtaken request.
                        if (r.generation != newest())
                            throw SupersededRequest();
                        throw;
                    }
                };
                // PLUG-39 step 1b (jrp, 13 November 2026): a file holding
                // the filter that plays needs nothing prepared and keeps it
                // and its history, as in VST3 and the Audio Unit; HostFilter
                // compared the decoded filter in full, never the name.
                std::optional<HostProcessor::Replacement> prepared;
                if (!c.playing)
                    prepared.emplace(prepare());
                pause_at(p, WorkerPoint::prepared);
                // 2. The last check, after preparation.
                if (r.generation != newest())
                    throw SupersededRequest();
                pause_at(p, WorkerPoint::checked);
                if (!prepared) {
                    if (p.host()->keep(c))
                        return;
                    // Its processor met a fault, so it starts afresh, as
                    // before PLUG-38.
                    prepared.emplace(prepare());
                    if (r.generation != newest())
                        throw SupersededRequest();
                }
                // 3. Publish. From here on run() must not mute: the filter is
                // accepted (HostFilter::load commits without throwing).
                p.unfiltered.store(false, std::memory_order_release);
                p.host()->publish(std::move(*prepared));
            },
            request, p.host()); // run() goes on during preparation: one fault snapshot.
    } catch (const SupersededRequest&) {
        return Outcome::superseded;
    } catch (...) {
        return failed();
    }
    p.installed = r.generation;
    p.installed_path = std::move(kept_path);
    p.handled = std::max(p.handled, r.generation);
    p.update_status();
    p.note_list_entry();
    p.search_estimate(); // PLUG-74: none wanted: work() found it in place.
    return Outcome::installed;
}

// LV2-7, under the control lock: builds a processor with the newest Latency
// and offers it to run(), as an activation builds one. The old one plays
// until run() takes it; if the new one cannot be built, the old one keeps
// playing and the log says why. The new processor starts without history, so
// the sound pauses for the new latency plus the filter's own delay, as in the
// other formats.
void apply_latency(Instance& p) noexcept {
    p.record_dropped();
    const auto frames = p.latency_setting.wanted.load(std::memory_order_relaxed);
    if (!p.host()) // Inactive: the next activation builds it.
        return;
    p.latency_setting.settled.store(frames, std::memory_order_relaxed);
    const auto before = p.host()->latency_frames();
    if (before == frames)
        return;
    p.log_faults(); // Before the processor that counted them goes.
    // DIAG-10 (jrp, 21 November 2026): the status port stays at Active while
    // the new processor is built, as the old one plays on; the log says so.
    try { // Best effort: out of memory for the line changes nothing else.
        p.log_note("Latency " + std::to_string(frames) + " frames chosen; the plug-in keeps " +
                   std::to_string(before) + " frames while a processor for it is built.");
    } catch (...) {
    }
    // PLUG-71: the same change in every format; run() takes the new
    // processor at the start of its next call.
    auto settings = p.settings();
    settings.latency = frames;
    const auto change = change_latency(p.filter, p.layout, p.max_block, settings,
                                       p.bypass.load(std::memory_order_relaxed), before, nullptr,
                                       [&p](std::unique_ptr<HostProcessor> next) noexcept {
                                           pause_at(p, WorkerPoint::latency_built);
                                           p.stage(std::move(next));
                                       });
    p.update_status();
    if (!change.line.empty()) // Empty when memory ran out for it.
        change.problem ? p.log_error(change.line) : p.log_note(change.line);
}

// PLUG-74, under the control lock in work(): Estimated's estimate is found
// in place, as before PLUG-74, rather than on `estimator`'s thread. work()
// already runs off the host's audio and main threads, and while the host
// renders offline it runs inside run(), so a render plays the estimate from
// the block after the request whatever the figure cache holds.
class EstimatesInPlace {
  public:
    explicit EstimatesInPlace(Instance& p) noexcept : p_(p) {
        p_.filter.find_estimates_later(false);
    }
    ~EstimatesInPlace() {
        p_.filter.find_estimates_later(true);
    }
    EstimatesInPlace(const EstimatesInPlace&) = delete;
    EstimatesInPlace& operator=(const EstimatesInPlace&) = delete;

  private:
    Instance& p_;
};

// Counts a work() call in progress, for cleanup().
class WorkCall {
  public:
    explicit WorkCall(Instance& p) : p_(p) {
        p_.working.fetch_add(1, std::memory_order_acq_rel);
    }
    ~WorkCall() {
        p_.working.fetch_sub(1, std::memory_order_acq_rel);
    }
    WorkCall(const WorkCall&) = delete;
    WorkCall& operator=(const WorkCall&) = delete;

  private:
    Instance& p_;
};

LV2_Worker_Status work(LV2_Handle handle, LV2_Worker_Respond_Function respond,
                       LV2_Worker_Respond_Handle target, std::uint32_t size, const void* data) {
    auto& p = *static_cast<Instance*>(handle);
    const WorkCall call(p);
    Request r;
    if (size < sizeof r)
        return LV2_WORKER_ERR_UNKNOWN;
    std::memcpy(&r, data, sizeof r);
    if (r.kind == RequestKind::faults) { // DIAG-1: run()'s fault report; no answer.
        try {
            std::lock_guard lock(p.control);
            p.retire();
            // Faults counted since run() asked are covered too.
            if (!p.stopping.load(std::memory_order_relaxed))
                p.faults_reported.store(p.log_faults(), std::memory_order_relaxed);
        } catch (...) {
        }
        p.fault_report_queued.store(false, std::memory_order_release);
        return LV2_WORKER_SUCCESS;
    }
    if (r.kind == RequestKind::gain_mode) { // PLUG-10; no answer.
        try {
            std::lock_guard lock(p.control);
            const EstimatesInPlace in_place(p);
            p.retire();
            if (!p.stopping.load(std::memory_order_relaxed))
                apply_gain_mode(p);
        } catch (...) {
        }
        // After `gain_mode_setting.settled`: a mode chosen meanwhile asks again.
        p.gain_mode_setting.queued.store(false, std::memory_order_release);
        return LV2_WORKER_SUCCESS;
    }
    if (r.kind == RequestKind::latency) { // LV2-7; no answer.
        try {
            std::lock_guard lock(p.control);
            p.retire();
            if (!p.stopping.load(std::memory_order_relaxed))
                apply_latency(p);
        } catch (...) {
        }
        // After `latency_setting.settled`: a Latency chosen meanwhile asks again.
        p.latency_setting.queued.store(false, std::memory_order_release);
        return LV2_WORKER_SUCCESS;
    }
    if (r.kind != RequestKind::file || r.generation == 0)
        return LV2_WORKER_ERR_UNKNOWN;
    // A damaged request is still answered, as a failure, so the status does
    // not stay at Loading.
    const bool damaged = size - sizeof r != r.length || r.length > max_path_bytes;
    // If memory runs out, the answer still goes back, without a path.
    Response answer;
    answer.generation = r.generation;
    std::vector<std::byte> reply;
    try {
        std::lock_guard lock(p.control);
        if (p.stopping.load(std::memory_order_relaxed))
            return LV2_WORKER_SUCCESS;
        const EstimatesInPlace in_place(p);
        p.retire();
        try {
            const std::string path =
                damaged ? std::string()
                        : std::string(static_cast<const char*>(data) + sizeof r, r.length);
            p.record_dropped();
            answer.outcome = load_request(p, r, path, damaged);
            if (p.host())
                p.host()->collect();
            answer.installed = p.installed;
            answer.length =
                static_cast<std::uint32_t>(std::min(p.installed_path.size(), max_path_bytes));
            reply.resize(sizeof answer + answer.length);
            std::memcpy(reply.data(), &answer, sizeof answer);
            std::memcpy(reply.data() + sizeof answer, p.installed_path.data(), answer.length);
        } catch (...) {
            // ROBUST-7: memory ran out, maybe before the failure could be
            // recorded. Unless a newer request has overtaken it, the request
            // fails (an accepted filter, which has a filter, is unchanged).
            if (r.generation >= p.requested.load(std::memory_order_acquire)) {
                p.handled = std::max(p.handled, r.generation);
                p.fail_unrecorded();
            }
            answer.installed = 0;
            answer.length = 0;
            reply.clear();
        }
    } catch (...) { // The lock could not be taken.
        answer.installed = 0;
        answer.length = 0;
        reply.clear();
    }
    if (reply.empty())
        return respond(target, sizeof answer, &answer);
    return respond(target, static_cast<std::uint32_t>(reply.size()), reply.data());
}

LV2_Worker_Status work_response(LV2_Handle handle, std::uint32_t size, const void* data) {
    auto& p = *static_cast<Instance*>(handle);
    Response r;
    if (size < sizeof r || p.stopping.load(std::memory_order_relaxed))
        return LV2_WORKER_SUCCESS;
    std::memcpy(&r, data, sizeof r);
    if (size - sizeof r != r.length || r.length > max_path_bytes)
        return LV2_WORKER_ERR_UNKNOWN;
    // The status follows the newest request only; run() then shows the
    // record's status, which work() updated before it answered.
    if (r.generation == p.requested.load(std::memory_order_relaxed) && r.generation > p.answered)
        p.answered = r.generation;
    // The path follows the filter that plays, whichever answer reports it.
    p.report(r.installed, static_cast<const char*>(data) + sizeof r, r.length);
    return LV2_WORKER_SUCCESS;
}

const LV2_Worker_Interface worker_interface{work, work_response, nullptr};

// --- Audio thread -----------------------------------------------------------------

// A request run() answers itself: no worker, or the host could not queue it.
// An instance with no filter accepted fails its first load here, so it plays
// silence from now on, not its unfiltered input (the shared contract); the
// next control call records why. An accepted filter keeps playing.
void refuse_request(Instance& p, std::uint64_t generation, bool no_worker) {
    p.answered = p.refused_here = generation;
    p.dropped.store(generation << 1 | (no_worker ? 1 : 0), std::memory_order_release);
    if (!p.playing)
        return;
    // The count first, then the flag: the worker clears the flag before it
    // publishes, so a filter it publishes after this sees the flag clear or
    // is newer than the count, and is never silenced. An unfiltered
    // configuration that restore() published and run() has not yet picked up
    // is silenced as well.
    const auto published = p.playing->publications();
    if (p.unfiltered.load(std::memory_order_acquire)) {
        p.playing->mute(published);
        p.refused_mute = true;
    }
}

void request_file(Instance& p, const LV2_Atom* value) {
    const auto generation = p.requested.load(std::memory_order_relaxed) + 1;
    p.requested.store(generation, std::memory_order_release);
    if (!p.schedule) {
        refuse_request(p, generation, true);
        return;
    }
    const auto* text = static_cast<const char*>(LV2_ATOM_BODY_CONST(value));
    const auto length = strnlen(text, value->size);
    // On the stack: run() never allocates. The host copies what it needs.
    std::array<std::byte, sizeof(Request) + max_path_bytes> buffer;
    Request r;
    r.generation = generation;
    r.too_long = length > max_path_bytes ? 1 : 0;
    r.length = r.too_long ? 0 : static_cast<std::uint32_t>(length);
    std::memcpy(buffer.data(), &r, sizeof r);
    std::memcpy(buffer.data() + sizeof r, text, r.length);
    if (p.schedule->schedule_work(p.schedule->handle,
                                  static_cast<std::uint32_t>(sizeof r + r.length),
                                  buffer.data()) != LV2_WORKER_SUCCESS)
        refuse_request(p, generation, false);
}

void read_messages(Instance& p) {
    if (!p.control_in)
        return;
    const auto& u = p.uris;
    // Walk the host's buffer as bytes. The events follow the sequence header,
    // and each must fit inside the size the host reports.
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(p.control_in);
    const std::size_t end = sizeof(LV2_Atom) + p.control_in->atom.size;
    std::size_t at = sizeof(LV2_Atom_Sequence);
    while (at + sizeof(LV2_Atom_Event) <= end) {
        const auto* event = reinterpret_cast<const LV2_Atom_Event*>(bytes + at);
        const std::size_t body_end = at + sizeof(LV2_Atom_Event) + event->body.size;
        if (body_end > end)
            break;
        at += sizeof(LV2_Atom_Event) + lv2_atom_pad_size(event->body.size);
        if (!lv2_atom_forge_is_object_type(&p.forge, event->body.type))
            continue;
        const auto* object = reinterpret_cast<const LV2_Atom_Object*>(&event->body);
        const LV2_Atom* property = nullptr;
        const LV2_Atom* value = nullptr;
        lv2_atom_object_get(object, u.patch_property, &property, u.patch_value, &value, 0);
        const bool ours = property && property->type == u.urid &&
                          reinterpret_cast<const LV2_Atom_URID*>(property)->body == u.filter_key;
        if (object->body.otype == u.patch_set && ours && value &&
            (value->type == u.path || value->type == u.string))
            request_file(p, value);
        else if (object->body.otype == u.patch_get && (!property || ours))
            p.notify = true; // Answer with the file that plays.
    }
}

// The notify port's sequence: patch:Set naming the file that plays, when
// there is news or a patch:Get to answer. Kept pending if the host's buffer
// is too small this time.
void write_notification(Instance& p) {
    if (!p.notify_out)
        return;
    auto& forge = p.forge;
    const auto capacity = p.notify_out->atom.size;
    lv2_atom_forge_set_buffer(&forge, reinterpret_cast<std::uint8_t*>(p.notify_out), capacity);
    LV2_Atom_Forge_Frame sequence;
    if (!lv2_atom_forge_sequence_head(&forge, &sequence, 0))
        return;
    if (p.notify) {
        const auto& u = p.uris;
        LV2_Atom_Forge_Frame object;
        bool written = lv2_atom_forge_frame_time(&forge, 0) &&
                       lv2_atom_forge_object(&forge, &object, 0, u.patch_set);
        written = written && lv2_atom_forge_key(&forge, u.patch_property) &&
                  lv2_atom_forge_urid(&forge, u.filter_key) &&
                  lv2_atom_forge_key(&forge, u.patch_value) &&
                  lv2_atom_forge_path(&forge, p.reported_path.data(),
                                      static_cast<std::uint32_t>(p.reported_length));
        if (!written) { // Too small: an empty sequence, and another try next time.
            p.notify_out->atom.type = forge.Sequence;
            p.notify_out->atom.size = sizeof(LV2_Atom_Sequence_Body);
            p.notify_out->body.unit = 0;
            p.notify_out->body.pad = 0;
            return;
        }
        lv2_atom_forge_pop(&forge, &object);
        p.notify = false;
    }
    lv2_atom_forge_pop(&forge, &sequence);
}

// The processor's fault total, while it exists.
std::uint64_t fault_total(const Instance& p) {
    return p.playing ? p.playing->faults().total() : 0;
}

Status shown_status(const Instance& p) {
    if (p.requested.load(std::memory_order_relaxed) > p.answered)
        return Status::loading;
    if (p.answered && p.refused_here == p.answered)
        return Status::load_failed;
    const auto shown = static_cast<Status>(p.shown.load(std::memory_order_relaxed));
    // A load failure comes first, as host_status() orders them.
    if (shown != Status::load_failed && p.playing && p.playing->faults_since_clear())
        return Status::fault;
    return shown;
}

// DIAG-1: new faults are explained by work(), outside the audio thread. One
// report at a time; a host without a worker explains them at the next save,
// restore, activation or deactivation.
void report_faults(Instance& p) {
    const auto total = fault_total(p);
    // Only for faults no report was scheduled for yet.
    if (!p.schedule || !p.playing || !p.playing->faults_since_clear() ||
        total <= p.faults_reported.load(std::memory_order_relaxed) ||
        p.fault_report_queued.exchange(true, std::memory_order_acq_rel))
        return;
    Request r;
    r.kind = RequestKind::faults;
    if (p.schedule->schedule_work(p.schedule->handle, sizeof r, &r) == LV2_WORKER_SUCCESS)
        p.faults_reported.store(total, std::memory_order_relaxed);
    else
        p.fault_report_queued.store(false, std::memory_order_release);
}

// Asks the worker to apply a newly chosen setting (WorkerSetting): LV2-7, a
// processor with the new Latency; PLUG-10, the new Gain mode. Without a
// worker, the next activation applies it (Estimated plays Clip-safe's figure
// until then); a full queue is tried again in the next call.
template <class T> void request_setting(Instance& p, WorkerSetting<T>& setting, RequestKind kind) {
    if (!p.schedule || !p.playing || setting.queued.load(std::memory_order_acquire))
        return;
    if (setting.wanted.load(std::memory_order_relaxed) ==
        setting.settled.load(std::memory_order_relaxed))
        return;
    setting.queued.store(true, std::memory_order_relaxed);
    Request r;
    r.kind = kind;
    if (p.schedule->schedule_work(p.schedule->handle, sizeof r, &r) != LV2_WORKER_SUCCESS)
        setting.queued.store(false, std::memory_order_relaxed);
}

void run(LV2_Handle handle, std::uint32_t frames) {
    auto& p = *static_cast<Instance*>(handle);
    const auto ni = p.layout.inputs, no = p.layout.outputs;
    // LV2-7, LV2-10: a processor built for a new Latency plays from this
    // call on. Held until run() returns, so the control side never frees it
    // meanwhile.
    const auto held = p.processors.hold<0>();
    if (auto* next = held.get(); next && next->serial() != p.played) {
        // Built before a first load this callback's predecessors refused:
        // silent like the one it replaces. The count first, then the flag,
        // as in refuse_request: a filter the worker publishes into it is
        // never silenced.
        if (p.refused_mute) {
            const auto published = next->publications();
            if (p.unfiltered.load(std::memory_order_acquire))
                next->mute(published);
        }
        p.played = next->serial();
        // Its fault count starts at 0; a report already queued counts from it.
        if (!p.fault_report_queued.load(std::memory_order_acquire))
            p.faults_reported.store(0, std::memory_order_relaxed);
    }
    p.playing = held.get();
    read_messages(p);
    read_settings(p);
    request_setting(p, p.latency_setting, RequestKind::latency);
    request_setting(p, p.gain_mode_setting, RequestKind::gain_mode);
    auto* host = p.playing;
    if (p.latency)
        *p.latency = static_cast<float>(host ? host->latency_frames() : default_host_latency);
    // lv2:enabled is 1 to process and 0 to bypass; anything else counts as on.
    const bool bypass = p.enabled && *p.enabled < .5f;
    p.bypass.store(bypass, std::memory_order_relaxed);
    if (!host) {
        // ROBUST-17: logged by the next control call. Hosts run() with no
        // frames to read output ports, which is not counted.
        if (frames)
            p.skipped.count(0);
        for (std::size_t c = 0; c < no; ++c)
            if (p.out[c])
                std::fill_n(p.out[c], frames, 0.f);
    } else {
        host->set_bypass(bypass);
        host->set_gain_db(p.gain_db.load(std::memory_order_relaxed));
        host->set_gain_mode(p.gain_mode_setting.wanted.load(std::memory_order_relaxed));
        host->set_mix(p.mix.load(std::memory_order_relaxed));
        std::array<const float*, max_channels> in{};
        std::array<float*, max_channels> out{};
        for (std::size_t done = 0; done < frames;) {
            const auto n = std::min<std::size_t>(frames - done, p.max_block);
            for (std::size_t c = 0; c < ni; ++c)
                in[c] = p.in[c] ? p.in[c] + done : nullptr;
            for (std::size_t c = 0; c < no; ++c)
                out[c] = p.out[c] ? p.out[c] + done : nullptr;
            if (!host->process(std::span(in).first(ni), std::span(out).first(no), n))
                for (std::size_t c = 0; c < no; ++c)
                    if (out[c])
                        std::fill_n(out[c], n, 0.f);
            done += n;
        }
    }
    // After processing, so a fault in this call shows at once.
    if (p.status)
        *p.status = static_cast<float>(shown_status(p));
    report_faults(p);
    write_notification(p);
    p.playing = nullptr; // `held` lets it go now.
}

void deactivate(LV2_Handle handle) {
    auto& p = *static_cast<Instance*>(handle);
    try {
        std::unique_lock lock(p.control, std::try_to_lock);
        if (!lock.owns_lock()) { // work() or save() in progress: wait for it.
            pause_at(p, WorkerPoint::deactivate_waits); // The tests' signal.
            lock.lock();
        }
        p.record_dropped();
        p.log_skipped(true); // ROBUST-17: all of them, at each start and stop.
        p.log_faults();
        p.drop_processors();
    } catch (...) {
    }
}

// Waits until the worker has worked every queued request that run() queues
// one at a time (a Latency, a Gain mode, a fault report) and no work() call
// is in progress. Gives up after 100 ms of waiting for a request no call has
// taken, as with a host that dropped its queue on deactivation, which LV2
// allows (JUCE's worker looks for work every millisecond). Without the
// control lock, which work() takes.
void wait_for_queued_requests(const Instance& p) noexcept {
    using clock = std::chrono::steady_clock;
    constexpr auto patience = std::chrono::milliseconds(100);
    auto since = clock::now();
    for (;;) {
        // The flags first: work() counts itself before it clears one.
        const bool queued = p.latency_setting.queued.load(std::memory_order_acquire) ||
                            p.gain_mode_setting.queued.load(std::memory_order_acquire) ||
                            p.fault_report_queued.load(std::memory_order_acquire);
        if (p.working.load(std::memory_order_acquire) > 0)
            since = clock::now();
        else if (!queued || clock::now() - since > patience)
            return;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void cleanup(LV2_Handle handle) {
    auto* p = static_cast<Instance*>(handle);
    try {
        {
            // Lets a save() or work() already in progress finish first.
            std::lock_guard lock(p->control);
            p->stopping.store(true, std::memory_order_relaxed);
            p->log_skipped(true); // ROBUST-17: run() after deactivation.
            p->drop_processors();
        }
        // LV2 requires the host to stop calling work() before cleanup(), but
        // JUCE's host still works what it queued, on the freed instance.
        // With `stopping` set, such a call returns at once.
        wait_for_queued_requests(*p);
        p->estimator.stop(); // PLUG-74: without the lock its search takes.
    } catch (...) {
    }
    delete p;
}

// --- State ------------------------------------------------------------------------

// state:mapPath and state:freePath, when the host passes them to save() or
// restore(). Without mapPath, paths are stored and read as they are.
class Paths {
  public:
    explicit Paths(const LV2_Feature* const* features)
        : map_(static_cast<const LV2_State_Map_Path*>(feature(features, LV2_STATE__mapPath))),
          free_(static_cast<const LV2_State_Free_Path*>(feature(features, LV2_STATE__freePath))) {}
    bool mapped() const {
        return map_ != nullptr;
    }
    std::string abstract(const std::string& absolute) const {
        return map_ ? take(map_->abstract_path(map_->handle, absolute.c_str()), absolute)
                    : absolute;
    }
    std::string absolute(const std::string& abstract) const {
        return map_ ? take(map_->absolute_path(map_->handle, abstract.c_str()), abstract)
                    : abstract;
    }

  private:
    std::string take(char* converted, const std::string& fallback) const {
        if (!converted)
            return fallback;
        std::string result;
        try {
            result = converted;
        } catch (...) {
            release(converted);
            throw;
        }
        release(converted);
        return result;
    }
    // As the host asks: with state:freePath if given, otherwise free().
    void release(char* converted) const {
        if (free_)
            free_->free_path(free_->handle, converted);
        else
            std::free(converted);
    }
    const LV2_State_Map_Path* map_;
    const LV2_State_Free_Path* free_;
};

LV2_State_Status save(LV2_Handle handle, LV2_State_Store_Function store, LV2_State_Handle state,
                      std::uint32_t, const LV2_Feature* const* features) {
    auto& p = *static_cast<Instance*>(handle);
    bool embedded = false; // The filter itself is stored.
    try {
        // PERF-26 (jrp's review of 7bd024f): what is saved is taken under
        // the lock, the filter shared rather than copied, with the file it
        // came from; it is encoded and stored after the lock is released,
        // so a long filter's save does not hold up the worker or a restore.
        HostSnapshot saved;
        std::string source;
        {
            std::lock_guard lock(p.control);
            p.retire();
            p.record_dropped();
            p.log_faults();
            // Reopening after a failed load stays silent. Bypass is the
            // lv2:enabled port and the settings are their ports (LV2-7),
            // which the host saves itself.
            saved = p.filter.snapshot();
            source = p.installed_path;
            if (p.host())
                p.host()->collect();
        }
        pause_at(p, WorkerPoint::saving);
        const auto bytes = encode_host_state(saved.view());
        const auto status = store(state, p.uris.state_key, bytes.data(), bytes.size(), p.uris.chunk,
                                  LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE);
        if (status != LV2_STATE_SUCCESS) {
            p.log_error(save_failure_message); // DIAG-1: the host may not say so.
            return status;
        }
        embedded = true;
        if (source.empty())
            return status;
        // The file the filter came from, mapped so the session can move.
        // Restore prefers the embedded copy above, so the filter is saved
        // even if this fails.
        const auto path = Paths(features).abstract(source);
        return store(state, p.uris.filter_key, path.c_str(), path.size() + 1, p.uris.path,
                     LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE);
    } catch (...) {
        try {
            if (!embedded)
                p.log_error(save_failure_message); // DIAG-1: the host may not say so.
        } catch (...) {                            // Out of memory for the message.
        }
        return LV2_STATE_ERR_UNKNOWN;
    }
}

// The embedded host state. Records any failure under `request` and sets the
// status restore() then reports; installs nothing.
std::optional<HostState> read_state(Instance& p, const void* value, std::size_t size,
                                    std::uint32_t type, const HostRequest& request,
                                    LV2_State_Status& status) {
    status = LV2_STATE_ERR_UNKNOWN;
    if (type != p.uris.chunk) {
        status = LV2_STATE_ERR_BAD_TYPE;
        p.filter.reject(HostFailureKind::state_unreadable,
                        Advice{"the saved project or preset holds Convolver's data as the "
                               "wrong type",
                               "Convolver saves its data as bytes, but this session or preset "
                               "holds something else there: it was changed by hand or by "
                               "another program.",
                               "Load the filter again, then save the session.",
                               "The LV2 type should be atom:Chunk, or xsd:base64Binary in a "
                               "preset file."},
                        request);
        return std::nullopt;
    }
    try {
        auto state = decode_host_state(std::span(static_cast<const std::byte*>(value), size));
        // The host restores the ports, which hold the settings: any a state
        // carries (another format's, VST3's) must not decide the estimate or
        // be applied (HostChange::settings).
        state.settings.reset();
        return state;
    } catch (const NewerHostState& e) {
        p.filter.reject(HostFailureKind::state_newer, state_read_message(e), request);
    } catch (const std::exception& e) {
        p.filter.reject(HostFailureKind::state_unreadable, state_read_message(e), request);
    }
    return std::nullopt;
}

// The saved filter path: an atom:Path (mapped back with state:mapPath), an
// atom:String, or PipeWire's bare value (type 0, maybe without a NUL).
std::optional<std::string> read_path(Instance& p, const void* value, std::size_t size,
                                     std::uint32_t type, const Paths& paths,
                                     const HostRequest& request) {
    if (type != p.uris.path && type != p.uris.string && type != 0) {
        p.filter.reject(HostFailureKind::state_unreadable,
                        Advice{"the saved filter path has the wrong type",
                               "Convolver saves the filter's path as text, but this session or "
                               "preset holds something else there: it was changed by hand or "
                               "by another program.",
                               "Choose the filter file again, then save the session.",
                               "The LV2 type should be atom:Path or atom:String."},
                        request);
        return std::nullopt;
    }
    const auto* text = static_cast<const char*>(value);
    auto path = std::string(text, strnlen(text, size));
    if (type == p.uris.path && paths.mapped())
        path = paths.absolute(path);
    if (path.size() > max_path_bytes) {
        p.filter.reject(HostFailureKind::filter_file,
                        Advice{"the saved filter path is longer than " +
                                   std::to_string(max_path_bytes) + " bytes",
                               {},
                               "Move the file to a folder with a shorter path, then "
                               "choose it again.",
                               {}},
                        request);
        return std::nullopt;
    }
    return path;
}

LV2_State_Status restore_locked(Instance& p, LV2_State_Retrieve_Function retrieve,
                                LV2_State_Handle state, const LV2_Feature* const* features) {
    p.retire();
    p.record_dropped();
    p.log_faults(); // Explained under the filter that played; a load clears them.
    std::size_t state_size = 0, path_size = 0;
    std::uint32_t state_type = 0, path_type = 0, flags = 0;
    const void* embedded = retrieve(state, p.uris.state_key, &state_size, &state_type, &flags);
    const void* saved_path = retrieve(state, p.uris.filter_key, &path_size, &path_type, &flags);
    // A request like any other, so answers to older ones no longer count.
    // run() never runs during restore(), so the audio side is ours here.
    const auto generation = p.requested.load(std::memory_order_relaxed) + 1;
    p.requested.store(generation, std::memory_order_release);
    p.answered = generation;
    p.handled = generation;
    const HostRequest from_state{HostFilterSource::state, "", generation};
    auto status = LV2_STATE_SUCCESS;
    std::optional<std::string> path;
    if (saved_path)
        path = read_path(p, saved_path, path_size, path_type, Paths(features), from_state);
    // LV2 fixes the rate and channels at instantiation, so the host's
    // configuration is always known and checked here. While active, a
    // prepared replacement is published (installed directly if no audio has
    // run yet); inactive, the next activation installs it.
    // PLUG-38: state holding the filter that plays keeps it and its history
    // (a preset that changes only Gain); the host restores the controls. If
    // memory ran out both building the processor at activation and recording
    // why, the silent fallback processor plays with no activation failure
    // recorded, and such a restore keeps the silence instead of retrying;
    // the next activation retries.
    const auto install = [&](const HostPlayback& c) {
        if (p.host())
            p.host()->play(c);
    };
    // The path that plays if a load succeeds, copied before anything is
    // published so that recording it cannot run out of memory. Running out
    // here, as in read_path(), returns an error with nothing changed.
    std::string kept_path = path.value_or("");
    bool loaded = false;
    if (!embedded && !saved_path) {
        // Neither property: LV2 requires falling back to defaults ("This
        // allows the host to reset the plugin state with an empty map"), so
        // this returns to an empty instance, clears any failure and path, and
        // supersedes loads still outstanding.
        try {
            p.filter.load(HostState{}, p.layout, install, from_state, p.host());
            loaded = true;
        } catch (...) {
        }
    }
    // PLUG-84 (jrp, 7 December 2026): restored state that is well formed is
    // kept even when it does not suit this instance's rate or ports, as in
    // VST3 and the Audio Unit: it plays silence with the reason (the port
    // shows Load failed) and is saved, so saving a session opened at
    // another rate never loses its filter. An embedded copy that does not
    // suit gives way first to the saved file, whose list may hold an entry
    // that does; only if the file gives none is the copy kept.
    std::optional<HostState> next;
    if (embedded)
        next = read_state(p, embedded, state_size, state_type, from_state, status);
    const bool embedded_suits =
        next && (next->list ? suits_host(*next->list, p.layout)
                            : !next->configuration || suits_host(*next->configuration, p.layout));
    const auto keep_embedded = [&] {
        try {
            // Bypass is the lv2:enabled port, which the host restores
            // itself; the state's bypass flag is ignored.
            p.filter.load(std::move(*next), p.layout, install, from_state, p.host(),
                          HostLoadCheck::keep_until_suited);
            loaded = true;
        } catch (...) {
            status = LV2_STATE_ERR_UNKNOWN;
        }
    };
    // A copy that does not suit, held back for the file to try first.
    const bool held_back = next && !embedded_suits && path;
    if (next && !held_back)
        keep_embedded();
    if (!loaded && path) { // The file: no usable embedded copy, or one held back.
        if (embedded && !held_back)
            p.log_rejection();
        HostRequest from_file{HostFilterSource::file, *path, generation};
        FilterFileFailure why;
        // With no copy to fall back on, a single filter that does not suit is
        // read as it is and kept, as a list with no entry that suits is.
        if (auto read = read_filter_file(*path, p.layout, detail::libsndfile_files(), why, nullptr,
                                         true, !held_back)) {
            try {
                p.filter.load(std::move(*read), p.layout, install, from_file, p.host(),
                              held_back ? HostLoadCheck::refuse_mismatch
                                        : HostLoadCheck::keep_until_suited);
                loaded = true;
                p.note_list_entry();
            } catch (...) {
            }
        } else {
            p.filter.reject(why.kind, std::move(why.message), from_file, why.filter());
        }
        if (!loaded && held_back) {
            // The file's reason, unless it is the copy's own mismatch again.
            if (const auto& r = p.filter.rejection(); r &&
                                                      r->kind != HostFailureKind::sample_rate &&
                                                      r->kind != HostFailureKind::channels)
                p.log_rejection();
            keep_embedded();
        }
    }
    if (loaded && p.filter.kept_unsuited())
        p.log_kept();
    if (loaded) {
        p.installed = generation;
        p.installed_path = std::move(kept_path);
        p.unfiltered.store(!p.filter.filter(), std::memory_order_release);
        p.refused_mute = false; // What run() refused no longer counts.
        status = LV2_STATE_SUCCESS;
        p.search_estimate(); // PLUG-74: in Estimated, off restore()'s thread.
    } else {
        p.filter.fail_request(p.host());
        if (status == LV2_STATE_SUCCESS)
            status = LV2_STATE_ERR_UNKNOWN;
    }
    p.update_status();
    if (!loaded || p.filter.failed())
        p.log_rejection(); // A rejection, or a saved failure: silence again, explained.
    p.report(p.installed, p.installed_path.data(), p.installed_path.size());
    return status;
}

LV2_State_Status restore(LV2_Handle handle, LV2_State_Retrieve_Function retrieve,
                         LV2_State_Handle state, std::uint32_t,
                         const LV2_Feature* const* features) {
    auto& p = *static_cast<Instance*>(handle);
    try {
        std::lock_guard lock(p.control);
        try {
            return restore_locked(p, retrieve, state, features);
        } catch (...) { // ROBUST-7: out of memory, maybe before the failure was recorded.
            p.fail_unrecorded();
            return LV2_STATE_ERR_UNKNOWN;
        }
    } catch (...) { // The lock could not be taken.
        return LV2_STATE_ERR_UNKNOWN;
    }
}

const LV2_State_Interface state_interface{save, restore};

// --- Test-only access (plugin.hpp) ------------------------------------------------

void read_failure(void* handle, void* context, void (*receive)(void*, const HostFailure*)) {
    auto& p = *static_cast<Instance*>(handle);
    try {
        std::lock_guard lock(p.control);
        const auto& f = p.filter.failure();
        receive(context, f ? &*f : nullptr);
    } catch (...) {
    }
}
const TestFailureAccess test_failure{read_failure};

void set_pause(void* handle, void* context, void (*pause)(void*, WorkerPoint)) {
    auto& p = *static_cast<Instance*>(handle);
    try {
        std::lock_guard lock(p.control);
        p.pause_context = context;
        p.pause = pause;
    } catch (...) {
    }
}
const TestWorkerAccess test_worker{set_pause};

const void* extension_data(const char* uri) {
    if (std::strcmp(uri, LV2_STATE__interface) == 0)
        return &state_interface;
    if (std::strcmp(uri, LV2_WORKER__interface) == 0)
        return &worker_interface;
    if (std::strcmp(uri, test_failure_uri) == 0)
        return &test_failure;
    if (std::strcmp(uri, test_worker_uri) == 0)
        return &test_worker;
    return nullptr;
}

const Descriptors& descriptors() {
    static const Descriptors all = [] {
        Descriptors d;
        for (std::size_t i = 0; i < layout_count; ++i) {
            d.uris[i] =
                std::string(identity::lv2_base_uri) + std::string(identity::fixed_layouts[i].id);
            d.list[i] = {d.uris[i].c_str(), instantiate, connect_port,  activate, run,
                         deactivate,        cleanup,     extension_data};
        }
        return d;
    }();
    return all;
}
} // namespace
} // namespace convolver::lv2

LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(std::uint32_t index) {
    try {
        const auto& all = convolver::lv2::descriptors().list;
        return index < all.size() ? &all[index] : nullptr;
    } catch (...) {
        return nullptr;
    }
}
