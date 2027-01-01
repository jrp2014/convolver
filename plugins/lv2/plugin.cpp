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
#include "host_instance.hpp"
#include "host_log.hpp"
#include "host_skipped.hpp"
#include "immortal.hpp"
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
#include <string_view>
#include <thread>

namespace convolver::lv2 {
namespace {
constexpr std::size_t max_channels = identity::max_fixed_channels;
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

// What a processor keeps from its start: the Latency, and whether it reports the
// filter's own delay (EDGE-13).
struct Timing {
    std::uint32_t latency = default_host_latency, reports_delay = 0;
    bool operator==(const Timing&) const = default;
};
// What the Convolver log says of the gain: the Gain mode, and whether Match
// loudness is on (EDGE-14).
struct Level {
    GainMode mode = GainMode::set;
    bool match_loudness = false;
    bool operator==(const Level&) const = default;
};

// What run() hands the worker; the host copies it. A file request's path
// follows, `length` bytes without a NUL.
enum class RequestKind : std::uint32_t {
    file = 0,   // Load a filter file (numbered from 1).
    faults = 1, // DIAG-1: log the faults run() saw; not answered.
    timing = 2, // LV2-7: build a processor with the newest Timing; not answered.
    level = 3,  // PLUG-10: log the newest Level; not answered.
};
struct Request {
    std::uint64_t generation = 0;
    std::uint32_t length = 0;
    std::uint32_t too_long = 0; // The path was longer than max_path_bytes and is left out.
    RequestKind kind = RequestKind::file;
    std::uint32_t pad = 0;
};
// What work() hands back to work_response(). The installed filter's path
// follows, `length` bytes without a NUL (empty when it came from state).
struct Response {
    std::uint64_t generation = 0; // The request answered.
    std::uint64_t installed = 0;  // The generation of the filter that plays.
    std::uint32_t length = 0;
    std::uint32_t pad = 0;
};

// ROBUST-30: if respond() fails, the host owes us no work_response().
// LV2 serialises work() calls. The worker and run() each own one buffer
// and exchange it with the third, passing ownership in both directions.
// A newer refused answer can replace one run() has not taken yet. Neither
// side waits, even when work() runs inside schedule_work().
class WorkerReplies {
  public:
    struct Reply {
        std::array<std::byte, sizeof(Response) + max_path_bytes> bytes{};
        std::uint32_t size = 0;
    };

    // Worker only.
    Reply& writing() noexcept {
        return replies_[writer_];
    }
    void keep(std::uint64_t generation) noexcept {
        if (generation <= newest_) // A host may work the requests out of order.
            return;
        newest_ = generation;
        writer_ = middle_.exchange(writer_ | ready, std::memory_order_acq_rel) & ~ready;
    }

    // Audio only. Only this reader clears the ready bit, so after the load
    // the exchange takes this answer or a newer one.
    const Reply* take() noexcept {
        if (!(middle_.load(std::memory_order_relaxed) & ready))
            return nullptr;
        reader_ = middle_.exchange(reader_, std::memory_order_acq_rel) & ~ready;
        return &replies_[reader_];
    }

  private:
    std::array<Reply, 3> replies_{};
    static constexpr std::size_t ready = 4;
    std::size_t writer_ = 0, reader_ = 1;
    std::atomic<std::size_t> middle_{2};
    std::uint64_t newest_ = 0;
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
    float* output_peak = nullptr;        // PLUG-10: the meters.
    float* overs = nullptr;
    const float* slot_in = nullptr;  // EDGE-4: 0, or a slot from 1.
    const float* match_in = nullptr; // EDGE-14: on above 0.
    const float* width_in = nullptr; // EDGE-26: percent.
    const float* delay_in = nullptr; // EDGE-13: on above 0.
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
    std::atomic<double> gain_db{0}, mix{1}, width{1};
    // LV2-7: the Latency and Report filter delay, which may not play yet. The
    // settled value is the one the newest processor was built with, or last
    // failed to be.
    WorkerSetting<Timing> timing_setting{{}};
    // PLUG-10: the Gain mode and Match loudness, which run() plays as they are
    // wanted; the settled value is what the control side last logged.
    WorkerSetting<Level> level_setting{{}};
    // EDGE-4: the slot the filter_slot port names, or max_bank_slots for none.
    std::atomic<std::uint32_t> asked_slot{max_bank_slots};
    // work() calls in progress, which cleanup() waits for before the
    // instance goes (LV2-9): file requests, unlike the requests above, can
    // queue several at a time, so no flag says when they are done.
    std::atomic<int> working{0};
    WorkerReplies replies;
    // The newest request: run() (patch:Set) and restore() count it.
    std::atomic<std::uint64_t> requested{0};
    // A request run() could not hand to the worker, for the next control
    // call to record: its generation times two, plus one without a worker.
    std::atomic<std::uint64_t> dropped{0};
    // Set at cleanup, under the control lock: later answers do nothing, and
    // work() returns at once (LV2-9: JUCE's host still works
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
    // The fault total the last report covers, which only decides when run()
    // asks for another: set by run() just before schedule_work() (put back
    // if the queue refuses) and by work() once it has logged, so work()'s
    // store always comes last, even when work() runs inside schedule_work()
    // (DIAG-46). Reset to 0 when run() adopts a new processor with no report
    // queued; a queued report's work() stores the new processor's total.
    // Logging cannot repeat a fault: HostFilter::observe() returns each one
    // once, under `control`. A fault the replaced processor counted after
    // the control side last observed it is never logged (DIAG-48).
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
    // A file request as run() hands it to the worker: here rather than on
    // the audio thread's stack (ROBUST-21). The host copies what it needs.
    std::array<std::byte, sizeof(Request) + max_path_bytes> request_bytes{};
    bool notify = false; // Send patch:Set with the reported path at the end of run().
    // run() muted the processor for a first load it refused, so a processor
    // it takes later must be muted too while nothing is installed.
    bool refused_mute = false;
    HostSettings settings() const noexcept {
        HostSettings s;
        s.gain_db = gain_db.load(std::memory_order_relaxed);
        s.mix = mix.load(std::memory_order_relaxed);
        s.width = width.load(std::memory_order_relaxed);
        const auto timing = timing_setting.wanted.load(std::memory_order_relaxed);
        s.latency = timing.latency;
        s.report_filter_delay = timing.reports_delay != 0;
        const auto level = level_setting.wanted.load(std::memory_order_relaxed);
        s.gain_mode = level.mode;
        s.match_loudness = level.match_loudness;
        return s;
    }
    // Control side: the newest processor, null while inactive.
    HostProcessor* host() const noexcept {
        return processors.newest();
    }
    // Control side, first in every call: frees the processors run() no longer
    // holds, and takes over the filter the filter_slot port chose
    // (HostFilter::follow()), which the log then says, or why it could not.
    void retire() noexcept {
        processors.reclaim();
        const auto slot = asked_slot.load(std::memory_order_acquire); // Before slots().
        const auto refused = filter.refused_slot();
        const bool moved = filter.follow(
            host(), layout, slot < max_bank_slots ? std::optional(slot) : std::nullopt);
        if (moved || (filter.refused_slot() && filter.refused_slot() != refused))
            log_note([&] { return slot_line(filter); });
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
    // port's values (port_status()).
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
        // Out of memory for the message: the status port still shows it.
        if (const auto fresh = filter.observe(totals); fresh.any())
            log_error([&] { return fault_message(fresh); });
        return totals.total();
    }
    // ROBUST-17, control side: the blocks run() played with no processor
    // that skipped.take() says are due (`now`, at activation, deactivation
    // and cleanup: every one not yet logged).
    void log_skipped(bool now) noexcept {
        if (const auto n = skipped.take(now)[0]) // Out of memory: the count moves on.
            log_error([&] { return detail::not_running_line(n, true); });
    }
    // Why the newest request failed, or the saved failure it restored.
    void log_rejection() noexcept {
        if (filter.rejection()) // Out of memory for the line: the status port still shows it.
            log_error([&] {
                return rejected_line(filter, host() != nullptr,
                                     bypass.load(std::memory_order_relaxed));
            });
    }
    // PLUG-84: restored state kept although it does not suit this
    // instance's fixed rate or ports: what was loaded, why it is silent,
    // and that the session keeps it, then how long preparing it took
    // (accepted_line() ends with load_time_sentence(), PERF-16).
    void log_kept() noexcept {
        log_error([&] {
            auto line = accepted_line(filter, layout, layout, HostRequestKind::restore,
                                      HostLoadCheck::refuse_mismatch, false, settings(),
                                      bypass.load(std::memory_order_relaxed));
            const auto timing = load_time_sentence(filter).size();
            line.insert(line.size() - std::min(timing, line.size()),
                        " Convolver keeps it and saves it with the session, which plays it when "
                        "opened at the rate and with the channels it was made for.");
            return line;
        });
    }
    // ROBUST-19: `line` is a string or a callable that builds one
    // (detail::log_text()). Never throws, so a line that cannot be built
    // (out of memory) never interrupts the state change it explains; the
    // line is then dropped. A change that is not a problem (LV2-7: a new
    // Latency plays).
    template <class Text> void log_note(Text&& line) noexcept {
        const auto message = detail::log_text(std::forward<Text>(line));
        if (!message.empty())
            lv2_log_note(&logger, "Convolver %s: %s\n", name.c_str(), message.c_str());
    }
    // EDGE-1: the entry of a list kept whole that this instance's layout
    // plays is named, with the inputs it ignores, as the other formats' logs
    // name it at each start (jrp: the choice must be clear to the user).
    // Best effort: out of memory drops it.
    void note_list_entry() noexcept {
        if (!filter.list_entry() || filter.kept_unsuited())
            return;
        log_note([&] { return loaded_line(filter, std::optional<HostLayout>(layout)); });
    }
    // EDGE-4: a filter loaded while another plays, when it is heard.
    void note_waiting() noexcept {
        const auto waiting = host() ? host()->waiting_frames() : std::nullopt;
        const auto line = detail::log_text([&] { return waits_line(waiting, layout.sample_rate); });
        if (!line.empty())
            log_note(line);
    }
    // A problem, as log_note() takes it. Without the host's log feature this
    // prints to stderr, which is also where LV2 hosts send a plug-in's
    // unlogged diagnostics. One line per event (DIAG-2).
    template <class Text> void log_error(Text&& line) noexcept {
        const auto message = detail::log_text(std::forward<Text>(line));
        if (message.empty())
            return;
        const auto text =
            detail::log_text([&] { return detail::advice_line(Advice{.problem = message}); });
        if (!text.empty())
            lv2_log_error(&logger, "Convolver %s: %s\n", name.c_str(), text.c_str());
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
                    ? Advice{.problem =
                                 "this host gives Convolver no worker thread, so it cannot load "
                                 "a filter file",
                             .cause = "Loading a filter file needs the LV2 worker extension.",
                             .fix = "Load a preset or a saved session instead, or use a host that "
                                    "supports the worker."}
                    : Advice{.problem = "the host could not start loading the filter file",
                             .cause = "Its worker queue was full.",
                             .fix = "Choose the file again."},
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
// Fixed inline buffers keep descriptors() free of heap allocations so
// LeakSanitizer never flags them when a host unloads the library (dlclose).
constexpr std::size_t max_uri_bytes = [] {
    std::size_t longest = 0;
    for (const auto& layout : identity::fixed_layouts)
        longest = std::max(longest, std::string_view(identity::lv2_base_uri).size() +
                                        std::string_view(layout.id).size() + 1);
    return longest;
}();
struct Descriptors {
    std::array<std::array<char, max_uri_bytes>, layout_count> uris{};
    std::array<LV2_Descriptor, layout_count> list{};
};
const Descriptors& descriptors();

std::size_t layout_index(const LV2_Descriptor* d) {
    const auto& all = descriptors().list;
    for (std::size_t i = 0; i < all.size(); ++i)
        if (&all[i] == d || (d->URI && std::strcmp(all[i].URI, d->URI) == 0))
            return i;
    return all.size();
}

const void* feature(const LV2_Feature* const* features, const char* uri) {
    for (auto f = features; f && *f; ++f)
        if ((*f)->URI && std::strcmp((*f)->URI, uri) == 0)
            return (*f)->data;
    return nullptr;
}

LV2_Handle instantiate(const LV2_Descriptor* descriptor, double rate, const char*,
                       const LV2_Feature* const* features) {
    const auto index = layout_index(descriptor);
    auto* map = static_cast<LV2_URID_Map*>(const_cast<void*>(feature(features, LV2_URID__map)));
    // DIAG-1: a refused instance says why in the host's log (or on standard
    // error without one); the host itself only learns that it failed.
    // ROBUST-21: it never throws, as it may run in the catch below, where
    // memory has run out, and nothing may leave instantiate().
    const auto refuse = [&](const char* why) noexcept -> LV2_Handle {
        LV2_Log_Logger logger{};
        lv2_log_logger_init(
            &logger, map,
            static_cast<LV2_Log_Log*>(const_cast<void*>(feature(features, LV2_LOG__log))));
        try {
            // PLUG-55: the rate with a decimal point whatever the host's locale.
            lv2_log_error(&logger, "Convolver: Refused to start an instance at %s Hz: %s\n",
                          convolver::detail::general_text(rate, 6).c_str(), why);
        } catch (...) { // No memory for the rate's text.
            lv2_log_error(&logger, "Convolver: Refused to start an instance: %s\n", why);
        }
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
            // ROBUST-21: only the instance's own option, not one for a port.
            if (o->context != LV2_OPTIONS_INSTANCE || o->key != max_length || !o->value)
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
    else if (port == output_peak_port(ni, no))
        p.output_peak = static_cast<float*>(data);
    else if (port == overs_port(ni, no))
        p.overs = static_cast<float*>(data);
    else if (port == filter_slot_port(ni, no))
        p.slot_in = static_cast<const float*>(data);
    else if (port == match_loudness_port(ni, no))
        p.match_in = static_cast<const float*>(data);
    else if (port == width_port(ni, no))
        p.width_in = static_cast<const float*>(data);
    else if (port == report_filter_delay_port(ni, no))
        p.delay_in = static_cast<const float*>(data);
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
    if (p.width_in && std::isfinite(*p.width_in))
        p.width.store(std::clamp(static_cast<double>(*p.width_in) / 100, 0.0, max_width),
                      std::memory_order_relaxed);
    auto timing = p.timing_setting.wanted.load(std::memory_order_relaxed);
    if (p.latency_in && std::isfinite(*p.latency_in))
        timing.latency = static_cast<std::uint32_t>(nearest_latency(*p.latency_in));
    if (p.delay_in && std::isfinite(*p.delay_in))
        timing.reports_delay = *p.delay_in > 0 ? 1 : 0;
    p.timing_setting.wanted.store(timing, std::memory_order_relaxed);
    auto level = p.level_setting.wanted.load(std::memory_order_relaxed);
    if (p.gain_mode_in && std::isfinite(*p.gain_mode_in)) {
        const auto last = static_cast<float>(gain_mode_count - 1);
        level.mode = static_cast<GainMode>(
            static_cast<int>(std::clamp(std::round(*p.gain_mode_in), 0.f, last)));
    }
    if (p.match_in && std::isfinite(*p.match_in))
        level.match_loudness = *p.match_in > 0;
    p.level_setting.wanted.store(level, std::memory_order_relaxed);
}

// `error` is null when something other than a std::exception was thrown.
void record_activation_failure(Instance& p, const std::exception* error) noexcept {
    p.filter.fail_activation(error); // Recorded even out of memory (ROBUST-9).
}

// PLUG-10, under the control lock: applies the newest Level, which
// run() plays from its ports with the figures found when the filter was
// accepted, ramping to it. Returns the line that says so when the mode or, with
// the mode as it was, Match loudness changed, empty otherwise. Never throws.
GainModeChange choose_level(Instance& p) noexcept {
    const auto level = p.level_setting.wanted.load(std::memory_order_relaxed);
    const auto before = p.level_setting.settled.exchange(level, std::memory_order_relaxed);
    if (before == level)
        return {};
    auto chosen = p.settings();
    chosen.gain_mode = level.mode;
    chosen.match_loudness = level.match_loudness;
    GainModeChange change;
    if (before.mode != level.mode) {
        change = change_gain_mode(p.filter, chosen); // PLUG-64: the same in every format.
    } else {
        try { // Best effort: out of memory for the line changes nothing else.
            change.line =
                match_loudness_line(chosen, p.filter.gains(), p.filter.filter() != nullptr);
        } catch (...) {
        }
    }
    p.update_status();
    return change;
}

// PLUG-10, under the control lock: applies the newest Level
// (choose_level()) and logs it when it changed; in activate(), DIAG-23,
// before the processor is built, so the line names the figure it plays
// from its first frame. Never throws.
void apply_level(Instance& p) noexcept {
    const auto change = choose_level(p);
    if (change.line.empty()) // Out of memory for the line changes nothing else.
        return;
    if (change.problem)
        p.log_error(change.line);
    else
        p.log_note(change.line);
}

void activate_locked(Instance& p) {
    p.retire();
    p.record_dropped();
    p.log_skipped(true); // ROBUST-17: all of them, at each start and stop.
    p.log_faults();      // Before the processor that counted them goes.
    p.drop_processors();
    read_settings(p);
    const auto settings = p.settings();
    apply_level(p);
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
            // EDGE-20: for the filter a later load gives this processor.
            p.filter.give_outputs(*next);
            next->reset(); // Fully bypassed or silent, without a ramp.
        } catch (...) {
        }
        if (const auto& f = p.filter.failure()) // The line needs memory (ROBUST-7).
            p.log_error([&] { return detail::advice_line(failure_message(*f)); });
    }
    p.stage(std::move(next));
    // run() never runs during activate(), so the audio side is ours here:
    // run() plays this processor from its first call, as one it has adopted
    // already rather than one built for a new Latency.
    p.played = p.host() ? p.host()->serial() : 0;
    p.refused_mute = false;
    // Not asked for again unless chosen again, even if it could not be built.
    p.timing_setting.settled.store(p.timing_setting.wanted.load(std::memory_order_relaxed),
                                   std::memory_order_relaxed);
    p.unfiltered.store(!p.filter.filter(), std::memory_order_release);
    // A report the host dropped (some flush queued work on deactivation)
    // must not block later ones.
    p.fault_report_queued.store(false, std::memory_order_release);
    p.timing_setting.queued.store(false, std::memory_order_release);
    p.level_setting.queued.store(false, std::memory_order_release);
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

// Both worker loads and saved paths import only entries within LV2's port limit.
std::optional<HostState> read_lv2_filter(const std::string& path, const HostLayout& layout,
                                         FilterFileFailure& failure, bool keep_unsuited = false) {
    return read_filter_file(path, layout, detail::libsndfile_files(), failure, nullptr, true,
                            keep_unsuited, max_channels);
}

// EDGE-13, control side: the processor a load needs instead of the one that
// plays, as `c` has another delay for the host to be told; null when that one
// takes it. At its Latency: a new one is apply_timing()'s.
std::unique_ptr<HostProcessor> built_for_delay(const Instance& p, const HostPlayback& c) {
    const auto& playing = *p.host();
    if (playing.same_filter_delay(c) || !suits_host(*c.filter, p.layout))
        return nullptr;
    auto with = p.settings();
    with.latency = playing.latency_frames();
    with.report_filter_delay =
        p.timing_setting.settled.load(std::memory_order_relaxed).reports_delay != 0;
    return std::make_unique<HostProcessor>(c, p.max_block, with, p.layout.inputs);
}
// Its hand-over, once the load is accepted (HostInstance::install() does the same
// for the other formats). Nothing here can fail.
void stage_built(Instance& p, std::unique_ptr<HostProcessor> next) noexcept {
    const auto before = timing_of(*p.host()), after = timing_of(*next);
    p.filter.give_outputs(*next);
    next->set_bypass(p.bypass.load(std::memory_order_relaxed));
    next->reset();
    p.log_faults(); // Before the processor that counted them goes.
    p.filter.restarted();
    next->hold_fault_signal(p.filter.failure_shown());
    p.stage(std::move(next));
    p.log_note([&] { return latency_changed_line(before, after); });
}

// work()'s part under the lock: the three steps of the plan's "stale requests".
// `damaged`: the host passed a request whose length does not match.
void load_request(Instance& p, const Request& r, const std::string& path, bool damaged) {
    const auto newest = [&] { return p.requested.load(std::memory_order_acquire); };
    if (r.generation < newest())
        return; // Rapid loads coalesce to the newest.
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
    };
    if (damaged) {
        p.filter.reject(HostFailureKind::filter_file,
                        Advice{.problem = "the host damaged the filter request on its way to "
                                          "Convolver's worker thread",
                               .fix = "Choose the file again; if this repeats, report it "
                                      "to the host's developers."},
                        request);
        failed();
        return;
    }
    if (r.too_long) {
        p.filter.reject(HostFailureKind::filter_file,
                        Advice{.problem = "the filter file's path is longer than " +
                                          std::to_string(max_path_bytes) + " bytes",
                               .fix = "Move the file to a folder with a shorter path."},
                        request);
        failed();
        return;
    }
    // The step convolver-preset uses, for this instance's rate and channels
    // (a list chooses its entry as in the CLI; PLUG-9).
    FilterFileFailure why;
    auto next = read_lv2_filter(path, p.layout, why);
    pause_at(p, WorkerPoint::read);
    // 1. Already overtaken: stop before recording a failure or FFT planning.
    if (r.generation < newest())
        return;
    if (!next) {
        p.filter.reject(why.kind, std::move(why.message), request, why.filter(), why.host);
        failed();
        return;
    }
    std::unique_ptr<HostProcessor> built; // EDGE-13
    try {
        p.filter.load(
            std::move(*next), p.layout,
            [&](const HostPlayback& c) {
                if (!p.host()) { // Inactive: the next activation installs it.
                    if (r.generation != newest())
                        throw SupersededRequest();
                    return;
                }
                const auto prepare = [&]() -> std::optional<HostProcessor::Replacement> {
                    try {
                        built = built_for_delay(p, c);
                        return built ? std::nullopt : std::optional(p.host()->prepare(c));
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
                if (!c.held)
                    prepared = prepare();
                pause_at(p, WorkerPoint::prepared);
                // 2. The last check, after preparation.
                if (r.generation != newest())
                    throw SupersededRequest();
                pause_at(p, WorkerPoint::checked);
                if (!prepared && !built) {
                    if (p.host()->keep(c))
                        return;
                    // Its processor met a fault, so it starts afresh, as
                    // before PLUG-38.
                    prepared = prepare();
                    if (r.generation != newest())
                        throw SupersededRequest();
                }
                // 3. Publish. From here on run() must not mute: the filter is
                // accepted (HostFilter::load commits without throwing).
                p.unfiltered.store(false, std::memory_order_release);
                if (prepared)
                    p.host()->publish(std::move(*prepared));
            },
            request, p.host()); // run() goes on during preparation: one fault snapshot.
    } catch (const SupersededRequest&) {
        return;
    } catch (...) {
        failed();
        return;
    }
    if (built)
        stage_built(p, std::move(built));
    p.installed = r.generation;
    p.installed_path = std::move(kept_path);
    p.handled = std::max(p.handled, r.generation);
    p.update_status();
    p.note_list_entry();
    p.note_waiting();
}

// LV2-7 and EDGE-13, under the control lock: builds a processor with the newest
// Timing and offers it to run(), as an activation builds one. The old one plays
// until run() takes it; if the new one cannot be built, the old one keeps
// playing and the log says why. The new processor starts without history, so
// the sound pauses for the new latency plus the filter's own delay, as in the
// other formats.
void apply_timing(Instance& p) noexcept {
    p.record_dropped();
    const auto wanted = p.timing_setting.wanted.load(std::memory_order_relaxed);
    if (!p.host()) // Inactive: the next activation builds it.
        return;
    const auto settled = p.timing_setting.settled.exchange(wanted, std::memory_order_relaxed);
    const std::size_t frames = wanted.latency;
    const bool reports = wanted.reports_delay != 0;
    const auto before = p.host()->latency_frames();
    if (before == frames && p.host()->set_report_filter_delay(reports)) {
        if (settled.reports_delay != wanted.reports_delay)
            p.log_note([&] { return report_filter_delay_line(p.filter, reports); });
        return;
    }
    p.log_faults(); // Before the processor that counted them goes.
    // DIAG-10 (jrp, 21 November 2026): the status port stays at Active while
    // the new processor is built, as the old one plays on; the log says so.
    if (before != frames)
        p.log_note([&] { // Best effort: out of memory for the line changes nothing else.
            return "Latency " + std::to_string(frames) + " frames chosen; the plug-in keeps " +
                   std::to_string(before) + " frames while a processor for it is built.";
        });
    // PLUG-71: the same change in every format; run() takes the new
    // processor at the start of its next call.
    auto settings = p.settings();
    settings.latency = frames;
    settings.report_filter_delay = reports;
    const auto change = change_latency(p.filter, p.layout, p.max_block, settings,
                                       p.bypass.load(std::memory_order_relaxed), *p.host(), nullptr,
                                       [&p](std::unique_ptr<HostProcessor> next) noexcept {
                                           pause_at(p, WorkerPoint::latency_built);
                                           p.stage(std::move(next));
                                       });
    p.update_status();
    if (!change.line.empty()) // Empty when memory ran out for it.
        change.problem ? p.log_error(change.line) : p.log_note(change.line);
}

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

// A request of run()'s that needs no answer: `act` under the control lock,
// unless the instance is stopping, then `queued` is cleared, last, so that
// what run() asks for meanwhile (a setting chosen after `act` read it) is
// queued again. `what` it could not do, for the log.
LV2_Worker_Status settle(Instance& p, const char* what, std::atomic<bool>& queued,
                         const auto& act) noexcept {
    try {
        std::lock_guard lock(p.control);
        p.retire();
        if (!p.stopping.load(std::memory_order_relaxed))
            act();
    } catch (const std::exception& e) { // The lock could not be taken.
        p.log_error(
            [&] { return "The LV2 worker could not " + std::string(what) + ". " + e.what(); });
    }
    queued.store(false, std::memory_order_release);
    return LV2_WORKER_SUCCESS;
}

LV2_Worker_Status work(LV2_Handle handle, LV2_Worker_Respond_Function respond,
                       LV2_Worker_Respond_Handle target, std::uint32_t size, const void* data) {
    auto& p = *static_cast<Instance*>(handle);
    const WorkCall call(p);
    Request r;
    if (size < sizeof r)
        return LV2_WORKER_ERR_UNKNOWN;
    std::memcpy(&r, data, sizeof r);
    if (r.kind == RequestKind::faults) // DIAG-1: run()'s fault report.
        return settle(p, "report audio faults", p.fault_report_queued, [&]() noexcept {
            // Faults counted since run() asked are covered too.
            p.faults_reported.store(p.log_faults(), std::memory_order_relaxed);
        });
    if (r.kind == RequestKind::level) // PLUG-10
        return settle(p, "apply Gain mode", p.level_setting.queued,
                      [&]() noexcept { apply_level(p); });
    if (r.kind == RequestKind::timing) // LV2-7
        return settle(p, "apply Latency", p.timing_setting.queued,
                      [&]() noexcept { apply_timing(p); });
    if (r.kind != RequestKind::file || r.generation == 0)
        return LV2_WORKER_ERR_UNKNOWN;
    // A damaged request is still answered, as a failure, so the status does
    // not stay at Loading.
    const bool damaged = size - sizeof r != r.length || r.length > max_path_bytes;
    Response answer;
    answer.generation = r.generation;
    auto& reply = p.replies.writing();
    try {
        std::lock_guard lock(p.control);
        if (p.stopping.load(std::memory_order_relaxed))
            return LV2_WORKER_SUCCESS;
        p.retire();
        try {
            const std::string path =
                damaged ? std::string()
                        : std::string(static_cast<const char*>(data) + sizeof r, r.length);
            p.record_dropped();
            load_request(p, r, path, damaged);
            if (p.host())
                p.host()->collect();
        } catch (...) {
            // ROBUST-7: memory ran out, maybe before the failure could be
            // recorded. Unless a newer request has overtaken it, the request
            // fails (an accepted filter, which has a filter, is unchanged).
            if (r.generation >= p.requested.load(std::memory_order_acquire)) {
                p.handled = std::max(p.handled, r.generation);
                p.fail_unrecorded();
            }
        }
        answer.installed = p.installed;
        answer.length =
            static_cast<std::uint32_t>(std::min(p.installed_path.size(), max_path_bytes));
        std::memcpy(reply.bytes.data() + sizeof answer, p.installed_path.data(), answer.length);
    } catch (...) { // The lock could not be taken. Answer without a path.
    }
    std::memcpy(reply.bytes.data(), &answer, sizeof answer);
    reply.size = static_cast<std::uint32_t>(sizeof answer + answer.length);
    if (respond(target, reply.size, reply.bytes.data()) != LV2_WORKER_SUCCESS)
        p.replies.keep(answer.generation);
    // Even a synchronous host that forwards work()'s result to schedule_work()
    // must see success: we handled the request and kept its answer.
    return LV2_WORKER_SUCCESS;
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
    if (r.generation == p.requested.load(std::memory_order_relaxed) && r.generation > p.answered) {
        p.answered = r.generation;
        // LV2-14: a refused file is not the one that plays. Name the one that
        // does, unasked, so a host's file chooser (Jalv's) leaves the refused
        // choice instead of showing it as the filter.
        if (r.installed != r.generation)
            p.notify = true;
    }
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
    p.notify = true; // LV2-14: name the file that plays, not the refused one.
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
    auto& buffer = p.request_bytes;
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

// An atom's size rounded up to 8 bytes, as lv2_atom_pad_size() does, but
// in 64 bits, where a size near 4 GiB cannot wrap to 0 (ROBUST-21).
constexpr std::uint64_t padded(std::uint64_t size) noexcept {
    return (size + 7U) & ~std::uint64_t{7};
}

// ROBUST-18: the value of `key` among the properties of an object that lie
// in `bytes` from offset `first` to `last` (the end of the object's body),
// or null, read only where every property up to it lies wholly inside the
// object, whatever sizes the host's bytes claim (lv2_atom_object_get()
// checks only where each property starts). It walks the host's buffer, not
// the object's struct, as read_messages() does.
const LV2_Atom* object_value(const std::uint8_t* bytes, std::uint64_t first, std::uint64_t last,
                             LV2_URID key) noexcept {
    std::uint64_t at = first;
    while (at <= last && last - at >= sizeof(LV2_Atom_Property_Body)) {
        const auto* property =
            reinterpret_cast<const LV2_Atom_Property_Body*>(bytes + static_cast<std::size_t>(at));
        // ROBUST-21: in 64 bits, as a 32-bit build would wrap a huge size.
        const std::uint64_t length =
            sizeof(LV2_Atom_Property_Body) + std::uint64_t{property->value.size};
        if (length > last - at)
            return nullptr;
        if (property->key == key)
            return &property->value;
        const std::uint64_t step = padded(length);
        if (step > last - at)
            return nullptr;
        at += step;
    }
    return nullptr;
}

void read_messages(Instance& p) {
    if (!p.control_in)
        return;
    const auto& u = p.uris;
    // Walk the host's buffer as bytes. The events follow the sequence header,
    // and each must fit inside the size the host reports.
    // ROBUST-21: sums in 64 bits, so that on a 32-bit build a size near
    // 4 GiB cannot wrap round to a small one.
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(p.control_in);
    const std::uint64_t end = sizeof(LV2_Atom) + std::uint64_t{p.control_in->atom.size};
    std::uint64_t at = sizeof(LV2_Atom_Sequence);
    while (at <= end && end - at >= sizeof(LV2_Atom_Event)) {
        const auto* event =
            reinterpret_cast<const LV2_Atom_Event*>(bytes + static_cast<std::size_t>(at));
        const std::uint64_t body_start = at + sizeof(LV2_Atom_Event);
        const std::uint64_t body_size = event->body.size;
        if (body_size > end - body_start)
            break;
        const std::uint64_t body_end = body_start + body_size;
        const std::uint64_t step = sizeof(LV2_Atom_Event) + padded(body_size);
        at = step <= end - at ? at + step : end;
        // ROBUST-18: an object too short for its own type is not read.
        if (!lv2_atom_forge_is_object_type(&p.forge, event->body.type) ||
            event->body.size < sizeof(LV2_Atom_Object_Body))
            continue;
        const auto* object = reinterpret_cast<const LV2_Atom_Object*>(&event->body);
        const auto first = body_start + sizeof(LV2_Atom_Object_Body);
        const LV2_Atom* property = object_value(bytes, first, body_end, u.patch_property);
        const LV2_Atom* value = object_value(bytes, first, body_end, u.patch_value);
        const bool ours = property && property->type == u.urid &&
                          property->size == sizeof(LV2_URID) &&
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

Status shown_status(const Instance& p) {
    if (p.requested.load(std::memory_order_relaxed) > p.answered)
        return Status::loading;
    if (p.answered && p.refused_here == p.answered)
        return Status::load_failed;
    const auto shown = static_cast<Status>(p.shown.load(std::memory_order_relaxed));
    // A load failure or Mismatch comes first, as host_status() orders them.
    if (shown != Status::load_failed && shown != Status::mismatch && p.playing &&
        p.playing->faults_since_clear())
        return Status::fault;
    return shown;
}

// DIAG-1: new faults are explained by work(), outside the audio thread. One
// report at a time; a host without a worker explains them at the next save,
// restore, activation or deactivation. The total is stored before
// schedule_work(), so a work() that runs inside it, or on a quick worker
// thread, stores last (faults_reported, DIAG-46).
void report_faults(Instance& p) {
    const auto total = p.playing ? p.playing->faults().total() : 0;
    const auto previous = p.faults_reported.load(std::memory_order_relaxed);
    // Only for faults no report was scheduled for yet.
    if (!p.schedule || !p.playing || !p.playing->faults_since_clear() || total <= previous ||
        p.fault_report_queued.exchange(true, std::memory_order_acq_rel))
        return;
    p.faults_reported.store(total, std::memory_order_relaxed);
    Request r;
    r.kind = RequestKind::faults;
    if (p.schedule->schedule_work(p.schedule->handle, sizeof r, &r) != LV2_WORKER_SUCCESS) {
        // No work() ran for this request, so the old total is put back (a
        // stale request from before activation can only ask once more).
        p.faults_reported.store(previous, std::memory_order_relaxed);
        p.fault_report_queued.store(false, std::memory_order_release);
    }
}

// Asks the worker to apply a newly chosen setting (WorkerSetting): LV2-7, a
// processor with the new Timing; PLUG-10, the new Level. Without a
// worker, the next activation logs it (run() plays the new level at once);
// a full queue is tried again in the next call.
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

// EDGE-4: the slot the filter_slot port names, played from this call where the
// host may choose it.
void read_slot(Instance& p, HostProcessor& host) noexcept {
    constexpr auto last = static_cast<float>(max_bank_slots);
    const auto value = p.slot_in && *p.slot_in > 0 ? std::lround(std::min(*p.slot_in, last)) : 0L;
    const auto slot = static_cast<std::uint32_t>(value ? value - 1 : long{max_bank_slots});
    if (value && slot != host.chosen_slot())
        host.host_select(slot);
    p.asked_slot.store(slot, std::memory_order_release); // After it: see retire().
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
    if (const auto* reply = p.replies.take())
        work_response(handle, reply->size, reply->bytes.data());
    read_settings(p);
    request_setting(p, p.timing_setting, RequestKind::timing);
    request_setting(p, p.level_setting, RequestKind::level);
    auto* host = p.playing;
    if (p.latency)
        *p.latency =
            static_cast<float>(host ? host->reported_latency_frames() : default_host_latency);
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
        read_slot(p, *host);
        host->set_bypass(bypass);
        host->set_gain_db(p.gain_db.load(std::memory_order_relaxed));
        const auto level = p.level_setting.wanted.load(std::memory_order_relaxed);
        host->set_gain_mode(level.mode);
        host->set_match_loudness(level.match_loudness);
        host->set_mix(p.mix.load(std::memory_order_relaxed));
        host->set_width(p.width.load(std::memory_order_relaxed));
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
    // PLUG-10: the meters, from atomics the processor wrote (no allocation).
    if (p.output_peak) {
        const float level = host ? host->output_level() : 0.f;
        *p.output_peak = level > 0
                             ? std::clamp(20 * std::log10(level), meter_floor_db, meter_ceiling_db)
                             : meter_floor_db;
    }
    if (p.overs)
        *p.overs = host ? std::min(static_cast<float>(host->output_overs()), most_overs) : 0.f;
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
        p.retire();
        // The port says what it asks for at the next run(). What is restored
        // before that is not to be switched by what it said here.
        p.asked_slot.store(max_bank_slots, std::memory_order_relaxed);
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
        const bool queued = p.timing_setting.queued.load(std::memory_order_acquire) ||
                            p.level_setting.queued.load(std::memory_order_acquire) ||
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
            p.log_error([&] {
                return std::string(save_failure_message) + " LV2 status " + std::to_string(status) +
                       ".";
            });
            return status;
        }
        embedded = true;
        // EDGE-20: nor beside a version 7 state, which an earlier Convolver
        // refuses and would then play the file instead, without its mutes;
        // EDGE-4: nor would one file stand for two.
        if (source.empty() || saved.bank || saved.outputs || saved.never_unfiltered)
            return status;
        // The file the filter came from, mapped so the session can move.
        // Restore prefers the embedded copy above, so the filter is saved
        // even if this fails.
        const auto path = Paths(features).abstract(source);
        const auto path_status = store(state, p.uris.filter_key, path.c_str(), path.size() + 1,
                                       p.uris.path, LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE);
        // ROBUST-21: the session still holds the filter, which restore
        // prefers, so the save succeeded; the log says the path is missing.
        if (path_status != LV2_STATE_SUCCESS)
            p.log_error([&] {
                return "The filter was embedded, but its path could not be saved. LV2 status " +
                       std::to_string(path_status) + ".";
            });
        return LV2_STATE_SUCCESS;
    } catch (const std::exception& e) {
        p.log_error([&] {
            return std::string(embedded
                                   ? "The filter was embedded, but its path could not be saved."
                                   : save_failure_message) +
                   " " + e.what();
        });
        return embedded ? LV2_STATE_SUCCESS : LV2_STATE_ERR_UNKNOWN;
    } catch (...) {
        p.log_error(embedded ? "The filter was embedded, but its path could not be saved."
                             : save_failure_message);
        return embedded ? LV2_STATE_SUCCESS : LV2_STATE_ERR_UNKNOWN;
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
        p.filter.reject(
            HostFailureKind::state_unreadable,
            Advice{.problem = "the saved project or preset holds Convolver's data as the "
                              "wrong type",
                   .cause = "Convolver saves its data as bytes, but this session or preset holds "
                            "something else there: it was changed by hand or by another program.",
                   .fix = "Load the filter again, then save the session.",
                   .note = "The LV2 type should be atom:Chunk, or xsd:base64Binary in a "
                           "preset file."},
            request);
        return std::nullopt;
    }
    try {
        auto state = decode_host_state(std::span(static_cast<const std::byte*>(value), size));
        // The host restores the ports, which hold the settings: any a state
        // carries (another format's, VST3's) must not be applied
        // (HostChange::settings).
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
                                     const HostRequest& request, LV2_State_Status& status) {
    if (type != p.uris.path && type != p.uris.string && type != 0) {
        status = LV2_STATE_ERR_BAD_TYPE;
        p.filter.reject(HostFailureKind::state_unreadable,
                        Advice{.problem = "the saved filter path has the wrong type",
                               .cause =
                                   "Convolver saves the filter's path as text, but this session or "
                                   "preset holds something else there: it was changed by hand or "
                                   "by another program.",
                               .fix = "Choose the filter file again, then save the session.",
                               .note = "The LV2 type should be atom:Path or atom:String."},
                        request);
        return std::nullopt;
    }
    const auto* text = static_cast<const char*>(value);
    auto path = std::string(text, strnlen(text, size));
    // An empty path maps to nothing: a host may map it to its own folder.
    if (type == p.uris.path && paths.mapped() && !path.empty())
        path = paths.absolute(path);
    if (path.size() > max_path_bytes) {
        p.filter.reject(HostFailureKind::filter_file,
                        Advice{.problem = "the saved filter path is longer than " +
                                          std::to_string(max_path_bytes) + " bytes",
                               .fix = "Move the file to a folder with a shorter path, then "
                                      "choose it again."},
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
        path = read_path(p, saved_path, path_size, path_type, Paths(features), from_state, status);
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
    std::unique_ptr<HostProcessor> built; // EDGE-13
    const auto install = [&](const HostPlayback& c) {
        if (!p.host())
            return;
        built = built_for_delay(p, c);
        if (!built)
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
    // shows Mismatch) and is saved, so saving a session opened at
    // another rate never loses its filter. An embedded copy that does not
    // suit gives way first to the saved file, whose list may hold an entry
    // that does; only if the file gives none is the copy kept.
    std::optional<HostState> next;
    if (embedded)
        next = read_state(p, embedded, state_size, state_type, from_state, status);
    // EDGE-4: filters to compare never do: the file would replace them all.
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
        if (auto read = read_lv2_filter(*path, p.layout, why, !held_back)) {
            try {
                p.filter.load(std::move(*read), p.layout, install, from_file, p.host(),
                              held_back ? HostLoadCheck::refuse_mismatch
                                        : HostLoadCheck::keep_until_suited);
                loaded = true;
                p.note_list_entry();
            } catch (...) {
            }
        } else {
            p.filter.reject(why.kind, std::move(why.message), from_file, why.filter(), why.host);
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
    if (loaded && built)
        stage_built(p, std::move(built));
    if (loaded && p.filter.kept_unsuited())
        p.log_kept();
    if (loaded) {
        p.installed = generation;
        p.installed_path = std::move(kept_path);
        p.unfiltered.store(!p.filter.filter(), std::memory_order_release);
        p.refused_mute = false; // What run() refused no longer counts.
        p.note_waiting();
        status = LV2_STATE_SUCCESS;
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
    struct Cached {
        Descriptors d;
        Cached() {
            const std::string_view base = identity::lv2_base_uri;
            for (std::size_t i = 0; i < layout_count; ++i) {
                const std::string_view id = identity::fixed_layouts[i].id;
                auto& buf = d.uris[i];
                std::memcpy(buf.data(), base.data(), base.size());
                std::memcpy(buf.data() + base.size(), id.data(), id.size());
                buf[base.size() + id.size()] = '\0';
                d.list[i] = {buf.data(), instantiate, connect_port, activate,
                             run,        deactivate,  cleanup,      extension_data};
            }
        }
    };
    static detail::Immortal<Cached> all;
    return all.get().d;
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
