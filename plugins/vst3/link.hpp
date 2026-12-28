// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// VST3-26: how the edit controller reaches the processor of the same
// instance. The factory does not mark the processor distributable (flags 0,
// factory.cpp), so the SDK requires hosts to keep both halves in one process;
// the controller then calls the processor directly instead of exchanging
// settings, requests and answers in messages, which a host may deliver late
// or between two calls of a restore (VST3-15 to VST3-24).
//
// The processor owns a Bridge and registers it under a random key. The
// controller numbers each connection it makes (Bridges::stamp()) and sends
// the number in a pair_request_message; the processor answers with its key
// and that number in a pair_message, from notify() or, if the request came
// before the processor was connected, from its connect(). Every connect()
// also sends a pair_ask_message, and the controller asks again for its
// current connection, as the host may have dropped the request. The controller
// keeps the Bridge only for an answer to its current connection (VST3-27): a
// host that delivers late may pass on an earlier processor's answer after it
// connected the controller to another one, and that processor's key is still
// valid while it lives. A key that is unknown (another process, a closed
// processor) leaves the controller unpaired: it then shows the host's values
// and can load nothing. Messages carry no settings, so a late one has nothing stale in it:
// changed_message only says "read me again".
#include "convolver/host.hpp"
#include "host_report.hpp"
#include "immortal.hpp"
#include "output_settings.hpp"
#include "response_worker.hpp"
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <utility>

namespace convolver::vst3 {
// "key": the Bridge's key; "connection": the number from the request it answers.
inline constexpr const char* pair_message = "ConvolverPair";
// "connection": the controller's number for its current connection.
inline constexpr const char* pair_request_message = "ConvolverPairRequest";
// Carries nothing: "ask me", from a processor that has just connected.
inline constexpr const char* pair_ask_message = "ConvolverPairAsk";
// The processor changed in a call the host made to it (a restore, an
// activation, new buses): the controller reads it again on the UI thread.
// Host-driven setup must not synchronously request another host restart.
inline constexpr const char* lifecycle_message = "ConvolverLifecycle";
inline constexpr const char* changed_message = "ConvolverChanged";

// What the controller reads from the processor, all under one lock, so the
// parts agree.
struct PairView {
    // The window's report, which holds the Status line; PERF-64: none when
    // report_count is the one the controller passed, so it has this report.
    std::optional<HostReport> report;
    std::uint64_t report_count = 0; // HostReportCount's for that report.
    std::string format;             // The processor's log tag ("VST3 #2").
    HostSettings settings;
    bool bypass = false; // As the Status shows it.
    // Counts the times something other than the host's process() set the
    // settings (an accepted restore, a chosen preset that holds settings).
    // The controller takes Gain, Mix and Bypass only when it moved: between
    // two moves they are the host's, which passes them in process().
    std::uint64_t generation = 0;
    // EDGE-4: where Filter Slot is, and the count of loads and switches in the
    // window that may have moved it, which the controller takes as above.
    std::uint32_t slot = 0;
    std::uint64_t slot_moves = 0;
    std::uint32_t latency = 0; // What getLatencySamples() returns.
    // Bridges::stamp() at the last restore the processor accepted: a choice
    // the controller made while unpaired is sent only if it is newer.
    std::uint64_t restored_at = 0;
};
// PLUG-119: Manual chosen in the window, with the gain it takes over (and
// EDGE-14: Match loudness, ticked or cleared there, with its gain), and
// what the processor had before the host was told: its Gain and its last
// restore (PairView::restored_at).
struct TakenGain {
    double gain_db = 0, earlier_db = 0;
    bool match_loudness = false;
    std::uint64_t restored_at = 0;
};
// A file the window loads.
struct ChosenLoad {
    std::string path;
    // PLUG-119: read again by Reload or Auto-Reload rather than chosen, which
    // never changes Gain mode.
    bool reloaded = false;
    // PLUG-119: the Gain the window shows, which decides whether the default
    // still stands: an edit reaches the processor only at its next block,
    // which may not come while the host is stopped.
    double gain_db = 0;
    bool beside = false; // EDGE-4: HostRequest::beside.
};
// The outcome of a file the window chose, or of a waiting configuration list
// read again.
struct LoadAnswer {
    bool accepted = false;
    std::optional<HostSettings> settings; // A chosen preset's (PLUG-26).
    // PLUG-119: the file is far too loud for the default Gain, so Gain mode
    // is Estimated now (HostInstance::LoudFile).
    bool turned_down = false;
    std::uint32_t slot = 0; // EDGE-4: the one that plays, for Filter Slot.
};

// EDGE-4: what came of an edit of the filters compared: why it was refused, or
// as for a chosen file. Neither when it changed nothing.
struct ComparisonAnswer {
    Advice refused;
    LoadAnswer load;
};

// DIAG-43: sampled only for Copy Diagnostics. A parameter flush may set
// the next target without rendering any audio.
struct ParameterTrace {
    std::uint64_t received;
    double last_received;
    double last_audio;
};
struct AudioTrace {
    std::uint64_t segments;
    ParameterTrace bypass, mix, gain; // Gain is the Manual setting in dB.
};

// What the controller may ask of the processor; each call is made on the
// controller's thread and takes the processor's lock itself.
class ProcessorLink {
  public:
    // PERF-64: `report_shown` is the report_count of the report the
    // controller holds (0 for none); the report is built only if it changed.
    virtual PairView view(std::uint64_t report_shown = 0) = 0;
    virtual void chosen_latency(std::size_t frames) = 0;
    virtual void chosen_gain_mode(GainMode) = 0;
    virtual void chosen_match_loudness(bool) = 0;      // EDGE-14.
    virtual void chosen_report_filter_delay(bool) = 0; // EDGE-13.
    // PLUG-119: Gain otherwise reaches the processor in process() alone,
    // after the mode, which would play the old Gain until then. A Gain the
    // host has set since stays; after a restore nothing changes, and the
    // answer is false.
    virtual bool chosen_manual_gain(const TakenGain&) = 0;
    virtual LoadAnswer load_chosen(const ChosenLoad&) = 0;
    // EDGE-20: what the user did to the outputs (HostInstance::edit_outputs()).
    virtual OutputEdited edit_outputs(const OutputEdit&) = 0;
    // The copy of the .cfg that plays, with them in it, written to `path`; for
    // an empty one, whether it could be (save_aligned_copy()). Why not, or empty.
    virtual Advice save_aligned_copy(const std::string& path) = 0;
    // EDGE-4: and to the filters compared (HostInstance::edit_comparison()),
    // with the Gain the window shows, as ChosenLoad has it.
    virtual ComparisonAnswer edit_comparison(const ComparisonEdit&, double gain_db) = 0;
    // PairView::restored_at alone, for a window whose requests arrive
    // later than they were made (PLUG-112): one made before the last
    // restore is not carried out.
    virtual std::uint64_t restored_at() const noexcept = 0;
    // The window asks twice a second: observe due faults and read the view
    // under the same lock. Return no view when the controller must read
    // again after logging.
    virtual std::optional<PairView> poll_window(std::uint64_t report_shown) = 0;
    // PLUG-22: the Status reads Bypassed at once, not at the next block.
    virtual void show_bypass(bool) = 0;
    // DIAG-40: likewise Mix, on which Silent and the line's words depend.
    virtual void show_mix(double) = 0;
    // DIAG-43: reads the audio thread's atomics only, without the lock.
    virtual AudioTrace audio_trace() const noexcept = 0;
    // PLUG-22: the controller state's name, shown while that filter plays.
    virtual void offer_name(const std::string& name, const std::string& identity) = 0;
    // DIAG-1: explains processing faults in the log, now.
    virtual void explain_faults() = 0;
    // PLUG-10: the playing processor's output meters (none while the host
    // has the plug-in stopped), and the window's Clear Peaks.
    virtual std::optional<HostMeters> meters() = 0;
    virtual void reset_meters() = 0;
    // EDGE-2 step 7: the playing filter's response while the window shows
    // Response (HostInstance::response()), and when it stops showing it.
    // The response is shared, not copied: both halves are in one process.
    // Nothing while a load holds the control lock preparing a filter, so
    // the window never waits for it (as the Audio Unit's window).
    virtual std::optional<ResponseAnalysis::Answer> response() = 0;
    virtual void stop_response() = 0;
    // VST3-45: gain_reduction_db() (processor.hpp) for what plays now; the
    // last value while a load holds the control lock, so the host's poll
    // never waits for it.
    virtual double gain_reduction_db() = 0;

  protected:
    ~ProcessorLink() = default;
};

// Shared by the processor and the controllers that paired with it. The
// processor detaches before it goes, waiting for calls in progress; after
// that call() refuses and attached() is false.
class Bridge {
  public:
    explicit Bridge(ProcessorLink& processor) : processor_(&processor) {}
    template <class F> bool call(F&& f) {
        ProcessorLink* processor = nullptr;
        {
            std::lock_guard lock(mutex_);
            if (!processor_)
                return false;
            processor = processor_; // detach() may clear processor_ now; it waits for this call.
            ++calls_;
        }
        struct Done {
            Bridge& bridge;
            ~Done() {
                std::lock_guard lock(bridge.mutex_);
                if (--bridge.calls_ == 0)
                    bridge.idle_.notify_all();
            }
        } done{*this};
        std::forward<F>(f)(*processor);
        return true;
    }
    bool attached() {
        std::lock_guard lock(mutex_);
        return processor_ != nullptr;
    }
    void detach() {
        std::unique_lock lock(mutex_);
        processor_ = nullptr;
        idle_.wait(lock, [this] { return calls_ == 0; });
    }
    // The processor changed in a host call; the controller reads it again
    // at its next call on the UI thread (take_changed()).
    // A proxy may deliver the message after the next edit or on another
    // thread. Keep the reason here too. A setup cannot hide pending values.
    enum class Change { none, configuration, values };
    void changed(Change change = Change::values) noexcept {
        if (change == Change::values)
            changed_.store(change);
        else {
            auto empty = Change::none;
            changed_.compare_exchange_strong(empty, change);
        }
    }
    Change take_changed() noexcept {
        return changed_.exchange(Change::none);
    }

  private:
    std::mutex mutex_;
    std::condition_variable idle_;
    ProcessorLink* processor_; // Null once detached.
    int calls_ = 0;
    std::atomic<Change> changed_{Change::values};
};

// The process-wide table of processors by key. Keys are random, so a
// controller cannot reach another instance's processor by mistake.
class Bridges {
  public:
    static std::uint64_t add(std::shared_ptr<Bridge> bridge) {
        auto& t = table();
        std::lock_guard lock(t.mutex);
        std::uint64_t key = 0;
        do
            key = (static_cast<std::uint64_t>(t.random()) << 32) ^ t.random();
        while (key == 0 || t.bridges.count(key));
        t.bridges.emplace(key, std::move(bridge));
        return key;
    }
    static void remove(std::uint64_t key) noexcept {
        auto& t = table();
        std::lock_guard lock(t.mutex);
        t.bridges.erase(key);
    }
    static std::shared_ptr<Bridge> find(std::uint64_t key) {
        auto& t = table();
        std::lock_guard lock(t.mutex);
        const auto at = t.bridges.find(key);
        return at == t.bridges.end() ? nullptr : at->second.lock();
    }
    // A process-wide count that orders what the two halves did before they
    // paired (both live in one process).
    static std::uint64_t stamp() noexcept {
        static std::atomic<std::uint64_t> count{0};
        return ++count;
    }

  private:
    struct Table {
        std::mutex mutex;
        std::map<std::uint64_t, std::weak_ptr<Bridge>> bridges;
        std::mt19937 random{std::random_device{}()};
    };
    // VST3-41: never destroyed, as a host may release a processor after
    // static destruction (a later exit handler). A closed processor leaves
    // no entry, so unloading leaks at most the map's own empty node, which
    // only some standard libraries allocate.
    static Table& table() {
        static detail::Immortal<Table> t;
        return t.get();
    }
};
} // namespace convolver::vst3
