// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"
#include "convolver_identities.hpp"
#include "host_instance.hpp"
#include "host_report.hpp"
#include "host_skipped.hpp"
#include "link.hpp"
#include "pluginterfaces/vst/ivstparameterfunctionname.h"
#include "presonus.hpp"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "sound_files.hpp"
#include "vst3_controller_state.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace convolver::vst3 {
// Permanent class IDs from plugins/identities.json (PLUG-4); never change them.
inline const Steinberg::FUID processor_id(identity::vst3_processor_class_id[0],
                                          identity::vst3_processor_class_id[1],
                                          identity::vst3_processor_class_id[2],
                                          identity::vst3_processor_class_id[3]);
inline const Steinberg::FUID controller_id(identity::vst3_controller_class_id[0],
                                           identity::vst3_controller_class_id[1],
                                           identity::vst3_controller_class_id[2],
                                           identity::vst3_controller_class_id[3]);
// Parameter IDs from plugins/identities.json; never change them.
inline constexpr Steinberg::Vst::ParamID bypass_id = identity::vst3_bypass_parameter_id;
// DIAG-1: read-only, never automated or saved. Its value is a HostStatus and
// its text the instance's HostStatusLine, which the controller reads from the
// processor (link.hpp).
inline constexpr Steinberg::Vst::ParamID status_id = identity::vst3_status_parameter_id;
constexpr Steinberg::Vst::ParamValue normalized_status(HostStatus status) {
    return static_cast<Steinberg::Vst::ParamValue>(status) /
           static_cast<Steinberg::Vst::ParamValue>(host_status_names.size() - 1);
}
// The status value nearest `value`: a host that keeps normalized values as
// float hands back 4/7 (Fault, since DIAG-40 added Silent) as 0.5714286.
// Clamped first, so that no value reaches lround() out of its range
// (ROBUST-21); not a number reads as the first.
inline long status_index(Steinberg::Vst::ParamValue value) {
    const auto clamped = value > 0 ? std::min(value, Steinberg::Vst::ParamValue{1}) : 0.0;
    return std::lround(clamped *
                       static_cast<Steinberg::Vst::ParamValue>(host_status_names.size() - 1));
}
// PLUG-22: the controller state (ControllerState, encode_controller_state
// and decode_controller_state) is in vst3_controller_state.hpp, which
// convolver-preset shares (PLUG-31).
// VST3-16, for tests: called before the processor for a new Latency is
// built while active, for a choice or a restore that brings one (PERF-72);
// throwing from it makes that preparation fail.
inline void (*latency_preparation_for_tests)() = nullptr;
// VST3-16, for tests: process() calls it once it holds its processor.
inline void (*holding_for_tests)() = nullptr;
// PERF-72 (jrp's review of PR 696): called on the control thread just after
// a restore offers the processor built for its Latency, while process() may
// already play it.
inline void (*offered_for_tests)() = nullptr;
// PERF-26, for tests: getState() calls it after taking its snapshot and
// releasing the lock, before encoding.
inline void (*saving_for_tests)() = nullptr;
// VST3-43, for tests: setupProcessing() refuses a new largest block while
// active when it returns true. Through VST3 the processor's own limit is out
// of reach: 16 channels of the largest block, 2^20 frames, is exactly its
// limit of 2^24 samples.
inline bool (*refusing_max_frames_for_tests)() = nullptr;
// VST3-4: PLUG-10's settings as parameters, with the Audio Unit's IDs
// (docs/develop/plugin-contract.md#settings). Gain in dB (min_gain_db to
// max_gain_db, linear in decibels) and Mix in percent are automatable; the
// processor reads them from process()'s parameter changes, as Bypass.
// Latency is a list of host_latencies, not automatable: the controller
// gives a new choice to the processor (ProcessorLink::chosen_latency) and
// then asks the host to restart the component (kLatencyChanged). While
// active, the processor builds a processor with the new Latency and plays
// it before the call returns (VST3-16: REAPER reads getLatencySamples()
// inside restartComponent and does not restart the component), so the
// latency the host reads is the one that plays. All three are saved
// in the component state (host state version 3, defaults included: PLUG-35).
// IDs from plugins/identities.json; never change them.
inline constexpr Steinberg::Vst::ParamID gain_id = identity::vst3_gain_parameter_id;
inline constexpr Steinberg::Vst::ParamID mix_id = identity::vst3_mix_parameter_id;
inline constexpr Steinberg::Vst::ParamID latency_id = identity::vst3_latency_parameter_id;
// PLUG-10: Gain mode (Manual, Estimated or Clip-safe) is a list, not
// automatable, as Latency. The controller gives a new choice to the
// processor (ProcessorLink::chosen_gain_mode), which plays it from its next
// audio call with the figure found when the filter was accepted, ramping
// like a Gain change. Saved in the component state (host state version 4
// when not Set).
inline constexpr Steinberg::Vst::ParamID gain_mode_id = identity::vst3_gain_mode_parameter_id;
// EDGE-4 and VST3-2: which filter of a bank plays, slot A to H, automatable and
// flagged as the program change of the list Filter Bank, over the same slots.
// process() reads every point of it, as Bypass's, so a switch starts at its
// sample. The parameter always says what plays, unless it chose a slot that
// cannot: a restored state's slot and a switch in the window move it.
inline constexpr Steinberg::Vst::ParamID slot_id = identity::vst3_filter_slot_parameter_id;
// EDGE-14, EDGE-26 and EDGE-13 (docs/develop/plugin-contract.md): Match
// loudness, off or on, and Report filter delay, off or on, are chosen as Gain
// mode and Latency are, and Width, 0 to 200%, is automatable as Mix is.
inline constexpr Steinberg::Vst::ParamID match_loudness_id =
    identity::vst3_match_loudness_parameter_id;
inline constexpr Steinberg::Vst::ParamID width_id = identity::vst3_width_parameter_id;
inline constexpr Steinberg::Vst::ParamID report_filter_delay_id =
    identity::vst3_report_filter_delay_parameter_id;
inline constexpr Steinberg::Vst::ProgramListID filter_bank_id =
    identity::vst3_filter_bank_program_list_id;
inline constexpr std::size_t default_latency_index = 0;
static_assert(host_latencies[default_latency_index] == default_host_latency);
// The settings' normalized values (0 to 1), as the host and the controller
// hold them, and back.
double gain_db(Steinberg::Vst::ParamValue) noexcept;
Steinberg::Vst::ParamValue normalized_gain(double gain_db) noexcept;
std::size_t latency_frames(Steinberg::Vst::ParamValue) noexcept;
Steinberg::Vst::ParamValue normalized_latency(std::size_t frames) noexcept;
GainMode gain_mode(Steinberg::Vst::ParamValue) noexcept;
Steinberg::Vst::ParamValue normalized_gain_mode(GainMode) noexcept;
std::uint32_t filter_slot(Steinberg::Vst::ParamValue) noexcept;
Steinberg::Vst::ParamValue normalized_slot(std::uint32_t slot) noexcept;
double width(Steinberg::Vst::ParamValue) noexcept; // HostSettings::width.
Steinberg::Vst::ParamValue normalized_width(double width) noexcept;
// An off or on parameter, as Bypass has always been read.
constexpr bool switched_on(Steinberg::Vst::ParamValue value) noexcept {
    return value >= .5;
}
// VST3-45: the gain reduction a host's meter shows (presonus.hpp), in
// decibels: the cut the gain that plays (applied_gain_db(): Manual's Gain,
// or Estimated's or Clip-safe's figure; jrp, 21 December 2026) makes to the
// filtered signal while `running` (the host has activated the instance),
// not `bypassed`, with an accepted filter that suits the host
// (HostFilter::plays_suiting()). 0 otherwise, for a boost, and at Mix 0
// where there is a dry signal under `host` (dry_signal_rule()), since only
// that plays, as under bypass (jrp, 21 December 2026). Any other Mix keeps
// the cut: it applies to the filtered share.
double gain_reduction_db(const HostFilter&, bool running, const std::optional<HostLayout>& host,
                         const HostSettings&, bool bypassed) noexcept;
// One input and one output bus, each with 1 to 16 channels (counts may differ).
inline constexpr int min_bus_channels = identity::min_channels;
inline constexpr int max_bus_channels = identity::max_channels;
// The WAV channel-mask bits of a VST3 arrangement: bits 0 to 17 have the same
// meaning in both, and VST3 orders channels by bit. 0 (no named speakers) for
// any arrangement using other speakers, kMono (kSpeakerM) included.
std::uint32_t wav_speakers(Steinberg::Vst::SpeakerArrangement) noexcept;
// Reads or writes all `size` bytes, in as many calls as the stream takes:
// IBStream may transfer fewer bytes than asked and still succeed. False if it
// stops short. ROBUST-14: the controller's state too, which wrote once.
bool transfer(Steinberg::IBStream*, void* data, std::size_t size, bool writing);
// Reads restored state.
HostState read_state(Steinberg::IBStream*);
// PLUG-58: only what a state says before its filter, read past without
// keeping it (decode_host_state_header()). Throws as read_state() does for
// the length, a truncated stream and the header.
HostStateHeader read_state_header(Steinberg::IBStream*);
bool write_state(Steinberg::IBStream*, const HostState&);
bool write_state(Steinberg::IBStream*, const HostStateView&);
class Processor final : public Steinberg::Vst::AudioEffect, public ProcessorLink {
  public:
    Processor();
    ~Processor() override;
    // ROBUST-21: null, not an exception, if memory runs out.
    static Steinberg::FUnknown* create(void*) noexcept {
        try {
            return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor);
        } catch (...) {
            return nullptr;
        }
    }
    // VST3-26: registers the Bridge the controller pairs through (link.hpp);
    // terminate() detaches it.
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown*) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement*,
                                                     Steinberg::int32,
                                                     Steinberg::Vst::SpeakerArrangement*,
                                                     Steinberg::int32) override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(Steinberg::int32) override;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup&) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool) override;
    Steinberg::tresult PLUGIN_API setProcessing(Steinberg::TBool) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData&) override;
    // The latency the processor runs at while active, otherwise the chosen
    // Latency (VST3-4), with the filter's own delay where Report filter delay
    // asks for it (EDGE-13). A new choice plays at once (VST3-16), so a host that
    // reads this when asked to restart (kLatencyChanged) gets the new value,
    // as does one that restarts the component first, as the SDK describes.
    Steinberg::uint32 PLUGIN_API getLatencySamples() override {
        const auto running = active_latency_.load();
        return static_cast<Steinberg::uint32>(
            running != inactive ? running : latency_.load() + idle_delay_.load());
    }
    // How long the output keeps sounding after the input stops, measured at the
    // plug-in's output as Steinberg's tail test does: the filter's tail plus
    // the latency (VST3-8). Bypass and the empty instance's identity play the
    // input delayed by the latency, so even they report it. (EDGE-13: with a
    // delay reported beside it, that much longer than the sound.)
    Steinberg::uint32 PLUGIN_API getTailSamples() override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream*) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream*) override;
    // VST3-26: sends the Bridge's key (pair_message) when the controller
    // asks (pair_request_message), with the number of the connection it
    // asked from (VST3-27). On connecting, answers a request that came
    // first, and asks the controller to ask again (pair_ask_message).
    Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint*) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage*) override;
    // The filter's advisory notice (HostFilter::notice), for example output
    // speakers that differ from the host's arrangement; logged when it changes.
    Advice notice();
    // Why the last load failed or the instance plays silence (PLUG-8), as
    // HostFilter::failure() keeps it; logged in full, summarised by status().
    std::optional<HostFailure> failure();
    // What the Status parameter shows (DIAG-1).
    HostStatusLine status();
    // VST3-4: the settings the parameters hold (the latency as chosen).
    HostSettings settings() const noexcept;
    // DIAG-40: those settings with Mix as shown (show_mix()), for the
    // Status and the report.
    HostSettings shown_settings() const noexcept;
    HostSnapshot saved_state() const;

  private:
    // ProcessorLink (link.hpp), for the controller, which reaches them
    // through that interface only.
    PairView view(std::uint64_t report_shown) override;
    void chosen_latency(std::size_t frames) override;
    void chosen_gain_mode(GainMode) override;
    void chosen_match_loudness(bool) override;
    void chosen_report_filter_delay(bool) override;
    bool chosen_manual_gain(const TakenGain&) override;
    LoadAnswer load_chosen(const ChosenLoad&) override;
    OutputEdited edit_outputs(const OutputEdit&) override;
    Advice save_aligned_copy(const std::string& path) override;
    ComparisonAnswer edit_comparison(const ComparisonEdit&, double gain_db) override;
    std::uint64_t restored_at() const noexcept override {
        return restored_at_.load();
    }
    std::optional<PairView> poll_window(std::uint64_t report_shown) override;
    void show_bypass(bool) override;
    AudioTrace audio_trace() const noexcept override;
    void show_mix(double) override;
    void offer_name(const std::string& name, const std::string& identity) override;
    void explain_faults() override;
    std::optional<HostMeters> meters() override;
    void reset_meters() override;
    std::optional<ResponseAnalysis::Answer> response() override;
    void stop_response() override;
    double gain_reduction_db() override;
    // After a host call that may have changed what the controller shows,
    // outside the control lock: the Bridge is marked and the controller told
    // (changed_message or lifecycle_message), with nothing in the message to go stale.
    void signal_change(Bridge::Change change = Bridge::Change::values) noexcept;
    void send_key(std::uint64_t connection) noexcept;
    void detach_bridge() noexcept;
    // DIAG-1, under the control lock: takes the processor's fault counts into
    // the filter and queues their explanation for the log, with what the last
    // refused call held (ROBUST-16) and any skipped blocks
    // (observe_skipped()). True if there were new faults, so the status has
    // changed; a caller that writes the log only then also checks
    // whether core_.lines is empty.
    bool observe_faults() noexcept;
    // ROBUST-16, under the control lock: queues a line for each kind of skipped
    // block that skipped_.take() says is due (`now`, at activation and
    // deactivation: every one not yet logged).
    void observe_skipped(bool now) noexcept;
    // PLUG-27: while the host plays, confirms the filter it plays
    // (HostFilter::confirm(), which holds the fault signal to match). Under
    // the control lock.
    void confirm_playing();
    // Audio thread: writes Fault to the Status parameter for new faults.
    void signal_faults(HostProcessor*, Steinberg::Vst::ProcessData&) noexcept;
    Steinberg::tresult arrange(Steinberg::Vst::SpeakerArrangement*, Steinberg::int32,
                               Steinberg::Vst::SpeakerArrangement*, Steinberg::int32);
    // EDGE-4: the slot Filter Slot shows. Under the control lock.
    std::uint32_t shown_slot() const noexcept {
        return core_.asked_slot().value_or(core_.filter.slot().letter);
    }
    HostStatusLine status_locked() const;
    Steinberg::tresult load_state(Steinberg::IBStream*);
    Steinberg::tresult activate(Steinberg::TBool);
    bool start_configured(); // Under the control lock, at the accepted rate and block limit.
    // Under the control lock, while active: gives the processor playing a
    // new largest block, or returns true if it cannot hold one that large.
    bool max_frames_refused(Steinberg::int32 frames) noexcept;
    HostLayout layout() const;
    std::optional<HostLayout> known_layout() const;
    template <class T>
    bool segment(HostProcessor&, Steinberg::Vst::ProcessData&, Steinberg::int32,
                 Steinberg::int32) noexcept;
    void mark_silence(Steinberg::Vst::ProcessData&) noexcept;
    // PERF-7, audio thread: the outputs every segment of this process()
    // call wrote only zeros to (HostProcessor::silent_outputs()).
    Steinberg::uint64 silent_outputs_ = 0;
    // VST3-4, under the control lock: a Latency chosen in the controller or restored.
    // While active, a processor with it replaces the running one at once
    // (VST3-16); if it cannot be built, the running one keeps playing and the
    // log says why. Never throws. EDGE-13: with whether the filter's delay is
    // reported, which is such a change where that delay is not 0.
    void choose_timing(std::size_t latency, bool report_filter_delay) noexcept;
    // PLUG-10, under the control lock: a Gain mode chosen in the controller or
    // restored, played from the next audio call and logged. Never throws.
    void choose_gain_mode(GainMode) noexcept;
    // EDGE-14: with Match loudness, chosen as the mode is.
    void choose_level(GainMode, bool match_loudness) noexcept;
    // Under the control lock: `store` changes several of Gain, Gain mode and
    // Match loudness, which segment() then takes together or not yet.
    template <class Store> void change_level(const Store& store) noexcept {
        level_changes_.fetch_add(1);
        store();
        level_changes_.fetch_add(1);
    }
    // While active: as choose_timing() hands over the processor it builds.
    void play_next(std::unique_ptr<HostProcessor>) noexcept;
    HostInstance::Restart restart_with() const noexcept;
    // The newest processor (null while inactive), which control calls use
    // under the control lock; process() may still play the one it replaced
    // until its next block (HostInstance::playing).
    HostProcessor* host() const noexcept {
        return core_.host();
    }
    // PLUG-39 step 6: under the control lock, after every change to the newest
    // processor or the accepted filter, the one place that writes the latency
    // and tail the host reads, from host() or, with none, the filter. Before the
    // host is notified, so it reads at once what the next block uses.
    void publish_timing() noexcept;
    // The control lock (HostInstance::Locked). Taking it first frees the
    // replaced processors process() no longer holds, so a processor a new
    // Latency replaced lives until the first control call after its reader
    // lets go. Only deactivation waits for a callback the host is still
    // running (PlayingProcessor::clear()).
    struct Locked {
        explicit Locked(Processor& p) : lock(p.core_) {}
        HostInstance::Locked lock;
    };
    // VST3-3: the common step of setState and a chosen file, under the control lock.
    // Loads `next` as `request.kind` and applies what HostFilter::load()
    // returns (HostChange): restored state's bypass and settings, or a
    // chosen .vstpreset's Gain, Mix and Latency when it holds them (PLUG-26).
    // Returns what it applied. Throws if it is refused, which HostFilter has
    // recorded. `loud`: PLUG-119, for a file chosen in the window.
    HostInstance::Installed install(HostState next, const HostRequest&,
                                    const HostInstance::LoudFile& loud = {});
    // What follows an accepted install(): the timing, and the settings and
    // bypass it changed.
    void settle(const HostInstance::Installed&, GainMode mode_before) noexcept;
    // install()'s settings and bypass, stored where process() reads them at
    // every block; with a processor built for a restored Latency
    // (PERF-72), before that processor is offered, so it plays them from
    // its first block, and not again after, which could undo an automation
    // value the audio thread applied meanwhile.
    void take(const HostInstance::Installed&) noexcept;
    // Under the control lock, after a refused request: a failed first load
    // plays silence, and the log says why (HostInstance::refuse()).
    void refused() noexcept;
    // VST3-3, a file the window chose: reads the filter file at its path (UTF-8) for
    // the host's rate and channels, as convolver-preset does, and loads it
    // as a state restore would; PLUG-26: or a Convolver .vstpreset
    // (read_chosen_file()). True if it was accepted. `answer` receives the
    // settings an accepted file changed, if any.
    bool load_file(const ChosenLoad&, LoadAnswer& answer);
    // load_file()'s reading and install(): false after recording why the
    // file was refused; throws when install() refuses it, or when memory runs
    // out.
    bool install_chosen(const ChosenLoad&, LoadAnswer& answer);
    // VST3-3, under the control lock: what the window's report says besides
    // the HostFilter (view() builds it). The window looks for unexplained
    // faults at most every ten seconds (HostInstance::faults_due()), so an
    // open window does not log a line twice a second, as in the Audio Unit.
    HostReportFacts report_facts() const;
    PairView view_locked(std::uint64_t report_shown);
    // PLUG-33: whether filter files can be chosen here (in the window, on
    // the systems that have one), for the report and the Status text.
    bool chooses_files() const noexcept;
    const detail::SoundFiles* files_; // Reads the sound files a chosen filter names.
    // PLUG-90: the filter, the processor process() plays (PLUG-39 step 3,
    // VST3-16: the control side offers a replacement and returns; process()
    // adopts the newest offer at its next call, holding it for the length of
    // that call; a later control call frees a replaced one it does not
    // hold), when the host's rate and buses count as known (PLUG-39 step 2,
    // PLUG-84), and the log lines. Under its
    // control lock (Locked), except what process() reads.
    HostInstance core_;
    HostReportCount report_count_; // PERF-64, under the control lock: view()'s.
    // HOST-24: activation owns the resources, not the transport. An
    // uninterrupted stream can negotiate another callback limit without
    // losing its history. A separate start requests a reset (ROBUST-18).
    // Only process() ever acts on the request, at a block boundary.
    enum class Stream { stopped, reset_pending, playing, continuing };
    static_assert(std::atomic<Stream>::is_always_lock_free);
    std::atomic<Stream> stream_{Stream::stopped};
    // DIAG-43: process() is the only writer. No log, lock or allocation
    // on the audio thread. No change to how automation is applied. Each
    // count is published (release) after the value it counts, and read
    // (acquire) before it, so that a count never shows with an older
    // value, such as the initial 0, on a weakly ordered CPU (ARM64).
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    static_assert(std::atomic<double>::is_always_lock_free);
    struct Trace {
        std::atomic<std::uint64_t> received{0};
        std::atomic<double> last_received{0}, last_audio{0};
        void receive(double value) noexcept {
            last_received.store(value, std::memory_order_relaxed);
            received.store(received.load(std::memory_order_relaxed) + 1, std::memory_order_release);
        }
        ParameterTrace read() const noexcept {
            return {received.load(std::memory_order_acquire),
                    last_received.load(std::memory_order_relaxed),
                    last_audio.load(std::memory_order_relaxed)};
        }
    };
    Trace bypass_trace_, mix_trace_, gain_trace_;
    std::atomic<std::uint64_t> segments_{0};
    std::atomic<bool> bypass_{false};
    // PLUG-22: Bypass as the Status and the report show it: the audio
    // thread's value, or the controller's when it told the processor first
    // (show_bypass()).
    std::atomic<bool> shown_bypass_{false};
    // VST3-4: Gain and Mix as process() last received them (or a state
    // restored), and the chosen Latency in frames.
    std::atomic<double> gain_db_{0}, mix_{1};
    // DIAG-40: Mix as the Status and the report show it, as shown_bypass_
    // does for Bypass: the audio thread's value, or the controller's when it
    // told the processor first (show_mix()).
    std::atomic<double> shown_mix_{1};
    // VST3-45: the gain reduction last reported, for a poll that finds the
    // control lock taken (gain_reduction_db()).
    std::atomic<double> gain_reduction_{0};
    std::atomic<std::size_t> latency_{default_host_latency};
    // PLUG-10: the Gain mode the audio thread plays (choose_gain_mode()).
    std::atomic<GainMode> gain_mode_{GainMode::set};
    static_assert(std::atomic<GainMode>::is_always_lock_free);
    // EDGE-14, EDGE-26 and EDGE-13, beside the settings above.
    std::atomic<bool> match_loudness_{false}, report_filter_delay_{false};
    std::atomic<double> width_{1};
    // Odd while change_level() stores.
    std::atomic<std::uint32_t> level_changes_{0};
    // What getLatencySamples() and getTailSamples() read without the control lock,
    // written only by publish_timing(): the newest processor's latency,
    // `inactive` with none (0 is a latency since PERF-2), and its tail, or
    // with none the accepted filter's.
    static constexpr std::size_t inactive = std::numeric_limits<std::size_t>::max();
    std::atomic<std::size_t> active_latency_{inactive};
    // EDGE-13: the accepted filter's own delay, if reported: what the next
    // start adds to the Latency.
    std::atomic<std::size_t> idle_delay_{0};
    // With the rate it counts at when it is not the host's (PLUG-46): the
    // accepted filter's while no processor plays (its own tail, in its own
    // frames); 0 while one plays. getTailSamples() converts it to the rate
    // of the host's accepted setupProcessing (host_rate_, 0 before one).
    std::atomic<HostTail> tail_{};
    static_assert(std::atomic<HostTail>::is_always_lock_free);
    std::atomic<double> host_rate_{0};
    // ROBUST-16: calls process() answered without playing the filter. A
    // call refused for not matching the host's setup is a fault
    // (HostProcessor::refuse_call()), shown as Audio fault; `refusal` keeps
    // what the last one held, for the log. The rest are skipped blocks no
    // fault counts (detail::SkippedCalls): refused with no processor to
    // count it (audio while inactive); played with no input (the bus
    // switched off or absent, or a channel without a buffer), so the filter
    // heard silence there; played with nowhere to write some or all of the
    // output. Counted by the audio thread, taken under the control lock.
    enum SkippedKind : std::size_t { skipped_inactive, skipped_no_input, skipped_no_output };
    detail::SkippedCalls<3> skipped_;
    // The last refused call: why (refused_shape or refused_channels), its
    // frames and the largest block set up then, and its buses' channels.
    // DIAG-47: written only by the audio thread (record_refusal()), for
    // every refused call, the ones HostProcessor refuses itself included,
    // under a sequence count that is odd while a record is written, so that
    // observe_faults() reads one call's figures or none, and explains each
    // record once.
    enum Refusal : std::int32_t { refused_shape = 1, refused_channels = 2 };
    std::atomic<std::uint32_t> refusal_sequence_{0};
    std::atomic<std::int32_t> refusal_{0}, refused_frames_{0}, refused_largest_{0},
        refused_inputs_{0}, refused_outputs_{0};
    // Control lock: the sequence count last explained.
    std::uint32_t refusal_explained_ = 0;
    // Audio thread: counts a call refused before it played, as a fault
    // with a processor and as a skipped block without one.
    void refuse_block(HostProcessor*, const Steinberg::Vst::ProcessData&,
                      Refusal = refused_shape) noexcept;
    // Audio thread: records a refused call's figures (above).
    void record_refusal(const Steinberg::Vst::ProcessData&, std::int32_t frames,
                        std::int32_t largest, Refusal) noexcept;
    // Audio thread: counts a call with no input or nowhere for its output.
    void count_missing_buffers(const Steinberg::Vst::ProcessData&) noexcept;
    int inputs_ = 2, outputs_ = 2;
    Steinberg::Vst::SpeakerArrangement input_arrangement_ = Steinberg::Vst::SpeakerArr::kStereo,
                                       output_arrangement_ = Steinberg::Vst::SpeakerArr::kStereo;
    // VST3-26, under the control lock: PairView::generation. PairView::restored_at.
    std::uint64_t generation_ = 0, slot_moves_ = 0; // PairView::slot_moves.
    std::atomic<std::uint64_t> restored_at_{0};
    std::shared_ptr<Bridge> bridge_;
    std::uint64_t bridge_key_ = 0;
    // VST3-27: the connection number of the controller's latest request; 0
    // before one came.
    std::atomic<std::uint64_t> pair_connection_{0};
    bool layout_refusal_logged_ = false; // Declined layouts are logged once per instance.
};
// The edit controller. It also tells hosts which parameter is the wet/dry
// mix (IParameterFunctionName, kDryWetMix), as the SDK's examples do.
// VST3-26: it reads and asks the processor of its instance directly through
// the Bridge it pairs with (link.hpp), and reads it again (refresh()) at its
// next call on the UI thread after the processor says it changed. Latency and
// Gain mode are the processor's, so the controller always shows the
// processor's. Gain, Mix and Bypass are the host's, which passes them to the
// processor in process(); the controller takes the processor's only when
// something else set them (PairView::generation), so a late refresh never
// undoes the host's newer value. Match loudness and Report filter delay are as
// Gain mode is, and Width as Mix. Every host callback comes from a call on the
// UI thread (the thread that initialized the controller).
class Controller final : public Steinberg::Vst::EditController,
                         public Steinberg::Vst::IParameterFunctionName,
                         public Steinberg::Vst::IUnitInfo,
                         public Presonus::IGainReductionInfo {
  public:
    static Steinberg::FUnknown* create(void*) noexcept {
        try {
            return static_cast<Steinberg::Vst::IEditController*>(new Controller);
        } catch (...) {
            return nullptr;
        }
    }
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown*) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    // Paired, the parameters show what the processor plays, which the host
    // restored first (the SDK's order), or, restoring the controller first,
    // once the processor's own restore says it changed. Unpaired, the
    // parameters show the state's values. VST3-29: made on another thread
    // than the UI thread, it takes effect at the next call on the UI thread.
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream*) override;
    Steinberg::Vst::ParamValue PLUGIN_API getParamNormalized(Steinberg::Vst::ParamID) override;
    // Bypass reads "Off" and "On"; accept them back, as hosts that let users
    // type a value need (VST3-8), with 0 and 1, and refuse other text.
    Steinberg::tresult PLUGIN_API getParamValueByString(Steinberg::Vst::ParamID,
                                                        Steinberg::Vst::TChar*,
                                                        Steinberg::Vst::ParamValue&) override;
    // VST3-2, IUnitInfo: one unit, the root, whose program list, Filter Bank, is
    // the slots under their present labels, as Filter Slot's values. The host
    // chooses a program with that parameter. Not the SDK's EditControllerEx1,
    // whose lists leave themselves registered in a controller the host drops
    // without terminate().
    Steinberg::int32 PLUGIN_API getUnitCount() override {
        return 1;
    }
    Steinberg::tresult PLUGIN_API getUnitInfo(Steinberg::int32 index,
                                              Steinberg::Vst::UnitInfo&) override;
    Steinberg::int32 PLUGIN_API getProgramListCount() override {
        return 1;
    }
    Steinberg::tresult PLUGIN_API getProgramListInfo(Steinberg::int32 index,
                                                     Steinberg::Vst::ProgramListInfo&) override;
    Steinberg::tresult PLUGIN_API getProgramName(Steinberg::Vst::ProgramListID,
                                                 Steinberg::int32 index,
                                                 Steinberg::Vst::String128) override;
    Steinberg::tresult PLUGIN_API getProgramInfo(Steinberg::Vst::ProgramListID, Steinberg::int32,
                                                 Steinberg::Vst::CString,
                                                 Steinberg::Vst::String128) override {
        return Steinberg::kResultFalse;
    }
    Steinberg::tresult PLUGIN_API hasProgramPitchNames(Steinberg::Vst::ProgramListID,
                                                       Steinberg::int32) override {
        return Steinberg::kResultFalse;
    }
    Steinberg::tresult PLUGIN_API getProgramPitchName(Steinberg::Vst::ProgramListID,
                                                      Steinberg::int32, Steinberg::int16,
                                                      Steinberg::Vst::String128) override {
        return Steinberg::kResultFalse;
    }
    Steinberg::Vst::UnitID PLUGIN_API getSelectedUnit() override {
        return Steinberg::Vst::kRootUnitId;
    }
    Steinberg::tresult PLUGIN_API selectUnit(Steinberg::Vst::UnitID unit) override {
        return unit == Steinberg::Vst::kRootUnitId ? Steinberg::kResultOk : Steinberg::kResultFalse;
    }
    Steinberg::tresult PLUGIN_API getUnitByBus(Steinberg::Vst::MediaType,
                                               Steinberg::Vst::BusDirection, Steinberg::int32,
                                               Steinberg::int32, Steinberg::Vst::UnitID&) override {
        return Steinberg::kResultFalse;
    }
    Steinberg::tresult PLUGIN_API setUnitProgramData(Steinberg::int32, Steinberg::int32,
                                                     Steinberg::IBStream*) override {
        return Steinberg::kResultFalse;
    }
    // VST3-11: the window (editor.hpp) for ViewType::kEditor; none on
    // systems without one yet.
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;
    // PLUG-22: the controller state holds the name of the filter file last
    // chosen in the window, with its extension, and that filter's identity
    // (HostReport::filter_identity), so the window names the filter after
    // the project is reopened, but only while that filter plays (a preset
    // or an undo may bring another). Never the file's folder. A preset made
    // by convolver-preset holds the same for the file it was made from
    // (PLUG-31). The format is in vst3_controller_state.hpp. setState offers
    // both to the processor, which names its report and the report's text
    // with them. Before PLUG-22 hosts saved an empty controller state, so an
    // empty stream, a shorter one or another version reads as no name, never
    // as a failure (VST3-8).
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream*) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream*) override;
    // VST3-26: asks the processor for its key (pair_request_message), so
    // pairing works in either connection order. VST3-27: each connection
    // starts unpaired and gets a new number, sent with the request; only the
    // answer that carries it pairs, and nothing pairs while disconnected.
    Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint*) override;
    Steinberg::tresult PLUGIN_API disconnect(Steinberg::Vst::IConnectionPoint*) override;
    // VST3-27: sends pair_request_message with the current connection's
    // number; nothing while disconnected.
    void ask_for_key();
    // The processor's pair_message, pair_ask_message and changed_message.
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage*) override;
    // A Status value from the host: the processor's audio thread writes
    // Fault as an output parameter change, and the host passes it on here;
    // the processor then explains it. A new Latency or Gain mode, from the
    // host or the window, goes to the processor, and a new Latency asks the
    // host to restart the component.
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID,
                                                     Steinberg::Vst::ParamValue) override;
    Steinberg::tresult performEdit(Steinberg::Vst::ParamID, Steinberg::Vst::ParamValue) override;
    // The window's part of a gesture, between beginEdit and endEdit.
    Steinberg::tresult edit_from_window(Steinberg::Vst::ParamID, Steinberg::Vst::ParamValue);
    // PLUG-119: Manual chosen in the window, taking over the gain that
    // played (manual_gain(), in decibels): Gain and Gain mode, as a gesture
    // each inside one group. EDGE-14: with `match_loudness`, that too, ticked or
    // cleared with the Gain with_match_loudness() gives.
    Steinberg::tresult manual_from_window(double gain,
                                          std::optional<bool> match_loudness = std::nullopt);
    // The Status parameter's current value reads as the processor's line; other
    // values (a host asking how a value would read) as their status name.
    Steinberg::tresult PLUGIN_API getParamStringByValue(Steinberg::Vst::ParamID,
                                                        Steinberg::Vst::ParamValue,
                                                        Steinberg::Vst::String128) override;
    // VST3-34: a value that is not a number converts as the parameter's
    // default; the SDK's list parameters cast it to an index.
    Steinberg::Vst::ParamValue PLUGIN_API
        normalizedParamToPlain(Steinberg::Vst::ParamID, Steinberg::Vst::ParamValue) override;
    Steinberg::Vst::ParamValue PLUGIN_API
        plainParamToNormalized(Steinberg::Vst::ParamID, Steinberg::Vst::ParamValue) override;
    std::string status_text() {
        std::lock_guard lock(status_lock_);
        return report_ ? report_->status.text : std::string();
    }
    // VST3-3: the window's report, read from the processor (none while
    // unpaired). PLUG-40: first a configuration list waiting for the host's
    // settings is read again, once the host plays audio; an accepted one
    // marks the project changed as a chosen file does.
    std::optional<HostReport> report();
    // Copy diagnostics: the report's text, the output meters (PLUG-10) and
    // this instance's recent log lines. Reads the log file: on the window's
    // thread only.
    std::string diagnostics();
    // DIAG-34: logs `line` under this instance's tag ("VST3 #2"), so Copy
    // Diagnostics, which copies the instance's own lines, includes it;
    // "VST3" until the processor has given the tag.
    void log(const std::string& line);
    // PLUG-10: the processor's output meters, for the window's Output
    // section (none while unpaired or while the host has the plug-in
    // stopped), and its Clear Peaks.
    std::optional<HostMeters> meters();
    void reset_meters();
    // EDGE-2 step 7: the playing filter's response for the window's
    // Response workspace (none while unpaired; what it read last while a
    // load holds the processor), and that it stopped showing it.
    ResponseAnalysis::Answer response();
    void stop_response();
    // Has the processor load the filter file at `path` (UTF-8); false if it
    // refused it, or the controller is unpaired. An accepted file changes the
    // component state without a parameter change, so the host is told the
    // project changed (IComponentHandler2::setDirty); a host without setDirty
    // is shown an edit of Latency that keeps its value instead (VST3-17).
    // `reloaded`: ChosenLoad::reloaded.
    bool load_file(const std::string& path, bool reloaded = false, bool beside = false);
    // EDGE-20: what the user did to the outputs in the window. Why it changed
    // nothing, for the window to say; empty when it was carried out. The host
    // is told that the project changed, but for solo, which is never saved.
    Advice edit_outputs(const OutputEdit&);
    // Save Aligned Copy… (ProcessorLink), which changes nothing here.
    Advice save_aligned_copy(const std::string& path);
    // EDGE-4: what the user did to the filters compared, as above.
    Advice edit_comparison(const ComparisonEdit&);
    // PLUG-112: the processor's stamp of the last restore it accepted
    // (PairView::restored_at); 0 before any, and for an unpaired controller.
    // The Linux window's requests arrive later than they were made, and one
    // made before a restore must not change the restored project.
    std::uint64_t restored_at();
    // IParameterFunctionName: Mix is the kDryWetMix parameter.
    Steinberg::tresult PLUGIN_API getParameterIDFromFunctionName(Steinberg::Vst::UnitID,
                                                                 Steinberg::FIDString,
                                                                 Steinberg::Vst::ParamID&) override;
    // VST3-45: the processor's gain_reduction_db(); 0 while unpaired.
    double PLUGIN_API getGainReductionValueInDb() override;

    OBJ_METHODS(Controller, EditController)
    DEFINE_INTERFACES
    DEF_INTERFACE(IParameterFunctionName)
    DEF_INTERFACE(IUnitInfo)
    DEF_INTERFACE(Presonus::IGainReductionInfo)
    END_DEFINE_INTERFACES(EditController)
    REFCOUNT_METHODS(EditController)

  private:
    // Calls `f` with the processor; false while unpaired, or once the
    // processor has gone (the controller is then unpaired).
    template <class F> bool with_processor(F&& f);
    // The Bridge, under bridge_lock_: a host may restore state (and so call
    // the processor) on another thread than the one that pairs.
    std::shared_ptr<Bridge> bridge() const;
    void set_bridge(std::shared_ptr<Bridge>);
    bool on_ui_thread() const noexcept;
    std::uint64_t current_connection() const; // connection_, under bridge_lock_.
    // On the UI thread: adopts a restore made on another thread, then reads
    // the processor if it said it changed or a read left something untold.
    void refresh_if_changed();
    // The caller has refreshed and checked the value is finite. In particular,
    // don't take another restore between checking and undoing a refused edit.
    Steinberg::tresult set_after_refresh(Steinberg::Vst::ParamID, Steinberg::Vst::ParamValue);
    // UI thread only. Even a restore to the value just refused supersedes it.
    std::uint64_t control_restores_ = 0;
    // The window's thread only: the response read last (response()).
    ResponseAnalysis::Answer response_read_;
    // VST3-29: what a restore sets while unpaired.
    struct RestoredSettings {
        explicit RestoredSettings(const HostStateHeader&);
        HostSettings settings;
        bool bypass;
        std::uint32_t slot;
    };
    Steinberg::tresult adopt_restore(const RestoredSettings&);
    // What refresh() tells the host (restartComponent). Everything: values
    // that changed (kParamValuesChanged) and a new latency (kLatencyChanged).
    // Latency: setComponentState leaves the values to the host, which reads
    // them after it. Nothing: inside a host's read (getParamNormalized,
    // VST3-31); a new latency is then told by the next refresh on the UI
    // thread. Lifecycle: as for a read, except that a status-only change
    // during host configuration does not request a parameter reload.
    // Status (VST3-42): as Lifecycle, except that a new Status asks the host
    // to reload at once, for a host that has read Status and so keeps a copy
    // (status_read_).
    enum class Announce { everything, latency, nothing, lifecycle, status };
    // VST3-29, on the UI thread: a restore the host made on another thread
    // takes effect, before anything else a host call does with the
    // controller's state (each call from the host that uses it calls this
    // first, directly or through refresh_if_changed()). Paired: the
    // processor's values are read (refresh(), told to the host as
    // `announce` says); unpaired: the state's are adopted.
    void take_restore_from_other_thread(Announce announce);
    // VST3-32, on the UI thread: the rest of pairing after a pair_message
    // (the name and choices the processor has not had, then a read that
    // takes all its values, told to the host as `announce` says); nothing
    // if none is unfinished.
    void finish_pairing(Announce announce);
    // On the UI thread: the parameters, the report and the latency the host
    // last read take the processor's (the class comment says which).
    // `adopt_all`: Gain, Mix and Bypass too (pairing, setComponentState).
    // `announce`: what the host is told (Announce).
    std::uint64_t shown_report_count();
    void refresh(bool adopt_all, Announce announce = Announce::everything);
    void apply_view(PairView view, bool adopt_all, Announce announce);
    // IComponentHandler::restartComponent, never inside another: flags asked
    // for while the host is in one are sent after it returns.
    void restart(Steinberg::int32 flags);
    // PLUG-26 and VST3-17 after an accepted file: a preset's settings as
    // edits, and the project marked changed.
    void accepted_file(const LoadAnswer&);
    // The state the host saves holds something new that none of its
    // parameters shows.
    void project_changed();
    mutable std::mutex bridge_lock_;
    std::shared_ptr<Bridge> bridge_; // Null while unpaired.
    // VST3-27, under bridge_lock_: the current connection's number
    // (Bridges::stamp()); 0 while disconnected.
    std::uint64_t connection_ = 0;
    std::thread::id ui_thread_;
    // When a choice or an edit the host made while unpaired was made
    // (Bridges::stamp(), 0 for none) and on which connection (connection_,
    // 0 for none). It belongs to the processor that pairs on that connection
    // or, made on none, to whichever pairs first (VST3-28, VST3-29), and
    // counts if that processor accepted no restore after it.
    struct Made {
        std::uint64_t at = 0, on = 0;
        bool ours(std::uint64_t connection) const {
            return on == 0 || on == connection;
        }
        bool counts(std::uint64_t restored_at, std::uint64_t connection) const {
            return at > restored_at && ours(connection);
        }
    };
    // The settings that are the processor's: chosen here, they go to it at
    // once.
    static constexpr std::array<Steinberg::Vst::ParamID, 4> chosen_ids{
        latency_id, gain_mode_id, match_loudness_id, report_filter_delay_id};
    // One of chosen_ids, chosen while unpaired, with when and on which
    // connection it was chosen: sent once paired if it counts. One record
    // (VST3-30), so taking or dropping the choice takes or drops when it was
    // made too.
    struct Unsent {
        Steinberg::Vst::ParamValue value;
        Made made;
    };
    std::array<std::optional<Unsent>, chosen_ids.size()> unsent_;
    // Gain, Mix, Width, Bypass or Filter Slot the host set while unpaired: kept
    // by the first read after pairing if it counts, then cleared.
    struct Edits {
        Made gain, mix, width, bypass, slot;
        // Null for a parameter of another kind.
        Made* of(Steinberg::Vst::ParamID) noexcept;
    };
    Edits edits_;
    // VST3-32 (pre-1.0 review of 0.19.21): what the controller learned from
    // the processor it is paired with, on the UI thread. One record, started
    // afresh at each pairing (finish_pairing()), so nothing read from one
    // processor is taken for another's after a reconnection.
    struct Paired {
        // The processor's generation and slot_moves when it was last read.
        std::uint64_t generation = 0, slot_moves = 0;
        // The latency the host was last asked to read (none before the
        // first read after pairing, which only records it).
        std::optional<std::uint32_t> latency_told;
        // What a parameter read (Announce::nothing) found and has not told
        // the host: values (kParamValuesChanged; VST3-31) or a new latency
        // (kLatencyChanged). The next call that may tell it does.
        // EDGE-4: or that a slot has another name (notifyProgramListChange()).
        bool values_untold = false, latency_untold = false, names_untold = false;
        bool untold() const noexcept {
            return values_untold || latency_untold || names_untold;
        }
    };
    Paired paired_;
    // VST3-32, under bridge_lock_: a pair_message accepted off the UI thread
    // left the rest of pairing (the name and choices sent, the first read)
    // to the next call on the UI thread.
    bool pairing_unfinished_ = false;
    // VST3-42: the host has read Status (getParamNormalized() or its text),
    // so it may show a copy that a new Status leaves out of date. Hosts that
    // keep their own copy (Carla 2.5.10's JUCE host) show only what they read
    // last. A host that never reads Status (Qtractor 1.5.11 lists no
    // read-only parameter) is never asked to reload for it during setup,
    // where a reload re-entered Qtractor's constructor (HOST-24). Any thread.
    std::atomic<bool> status_read_{false};
    // restart(), on the UI thread.
    bool restarting_ = false;
    Steinberg::int32 restart_waiting_ = 0;
    // The host may restore state (and so refresh) on another thread than the
    // one reading parameter text.
    std::mutex status_lock_;
    // VST3-3, under status_lock_: the report read last, from which the
    // Status text and Copy diagnostics come (PLUG-39 step 5), and its log tag.
    std::optional<HostReport> report_;
    // Under status_lock_: a slot's name from the report, or as an empty one.
    std::string slot_label(std::uint32_t slot) const;
    // Window thread only. The host accepting an edit and the processor
    // receiving it are separate observations.
    struct EditResult {
        double value;
        bool ok;
    };
    std::optional<EditResult> last_bypass_, last_mix_, last_gain_;
    std::string format_;
    std::uint64_t report_count_ = 0; // PERF-64: PairView::report_count for report_.
    // PLUG-22, under status_lock_: the name and filter identity the last
    // setState brought. getState saves the name the last report gives the
    // filter that plays ("filter saved name"), and this pair only when that
    // filter has none and the pair names it (VST3-31), or nothing plays.
    std::string name_, identity_;
    // VST3-29, under status_lock_: the last restore made on another thread
    // than the UI thread, not yet taken (take_restore_from_other_thread()).
    std::optional<RestoredSettings> restored_elsewhere_;
};
} // namespace convolver::vst3
