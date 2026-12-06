// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"
#include "convolver_identities.hpp"
#include "host_estimator.hpp"
#include "host_report.hpp"
#include "host_settling.hpp"
#include "link.hpp"
#include "playing_processor.hpp"
#include "pluginterfaces/vst/ivstparameterfunctionname.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "sound_files.hpp"
#include "vst3_controller_state.hpp"
#include <array>
#include <atomic>
#include <chrono>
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
#include <vector>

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
// The Status parameter's values, in HostStatus order, and a status as the
// parameter's normalized value.
inline constexpr auto& status_names = host_status_names;
constexpr Steinberg::Vst::ParamValue normalized_status(HostStatus status) {
    return static_cast<Steinberg::Vst::ParamValue>(status) /
           static_cast<Steinberg::Vst::ParamValue>(status_names.size() - 1);
}
// The status value nearest `value`: a host that keeps normalized values as
// float hands back 0.8 (Fault, since PLUG-22 added Bypassed) as 0.80000001.
inline long status_index(Steinberg::Vst::ParamValue value) {
    return std::lround(value * static_cast<Steinberg::Vst::ParamValue>(status_names.size() - 1));
}
// PLUG-22: the controller state (ControllerState, encode_controller_state
// and decode_controller_state) is in vst3_controller_state.hpp, which
// convolver-preset shares (PLUG-31).
// How the plug-in reads the sound files a chosen filter file names: macOS's
// AudioToolbox on macOS, as the Audio Unit does; libsndfile on Windows and
// Linux, as the command-line tool and the LV2 plug-in do (VST3-12).
// VST3-16, for tests: called before the processor for a new Latency is
// built while active; throwing from it makes that preparation fail.
inline void (*latency_preparation_for_tests)() = nullptr;
// VST3-16, for tests: process() calls it once it holds its processor.
inline void (*holding_for_tests)() = nullptr;
// PERF-26, for tests: getState() calls it after taking its snapshot and
// releasing the lock, before encoding.
inline void (*saving_for_tests)() = nullptr;
// CI-87, for tests: write_log() calls it with 0 before it waits for another
// thread's write_log() to finish, and with 1 once it has taken the queued
// lines, before writing them.
inline void (*writing_log_for_tests)(int stage) = nullptr;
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
// automatable, as Latency; Estimated may filter noise for a long filter
// before it can play, which the audio thread must not do. The controller
// gives a new choice to the processor (ProcessorLink::chosen_gain_mode); the
// processor finds the estimate if it needs it, publishes the filter with it
// (the crossfade covers the change) and then plays the new mode. Saved in
// the component state (host state version 4 when not Set).
inline constexpr Steinberg::Vst::ParamID gain_mode_id = identity::vst3_gain_mode_parameter_id;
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
// One input and one output bus, each with 1 to 8 channels (counts may differ).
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
    static Steinberg::FUnknown* create(void*) {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor);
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
    // Latency (VST3-4). A new choice plays at once (VST3-16), so a host that
    // reads this when asked to restart (kLatencyChanged) gets the new value,
    // as does one that restarts the component first, as the SDK describes.
    Steinberg::uint32 PLUGIN_API getLatencySamples() override {
        const auto running = active_latency_.load();
        return static_cast<Steinberg::uint32>(running != inactive ? running : latency_.load());
    }
    // How long the output keeps sounding after the input stops, measured at the
    // plug-in's output as Steinberg's tail test does: the filter's tail plus
    // the latency (VST3-8). Bypass and the empty instance's identity play the
    // input delayed by the latency, so even they report it.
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
    HostSnapshot saved_state() const;
    bool unchanged_state(const HostState&) const noexcept;
    // PLUG-74, tests: waits for the estimate search in progress, if any, and
    // gives what it found to the playing filter, as an activation does, so
    // a test that models Estimated's own figure reads it.
    void wait_for_estimate() noexcept;

  private:
    // ProcessorLink (link.hpp), for the controller, which reaches them
    // through that interface only.
    PairView view(std::uint64_t report_shown) override;
    void chosen_latency(std::size_t frames) override;
    void chosen_gain_mode(GainMode) override;
    LoadAnswer load_chosen(const std::string& path) override;
    std::optional<PairView> poll_window(std::uint64_t report_shown, LoadAnswer& retried) override;
    void show_bypass(bool) override;
    void offer_name(const std::string& name, const std::string& identity) override;
    void explain_faults(bool only_if_due) override;
    // After a host call that may have changed what the controller shows,
    // outside control_: the Bridge is marked and the controller told
    // (changed_message), with nothing in the message to go stale.
    void signal_change() noexcept;
    void send_key(std::uint64_t connection) noexcept;
    void ask_for_request() noexcept;
    void detach_bridge() noexcept;
    // `error` is null when something other than a std::exception was thrown.
    void record_activation_failure(const std::exception* error) noexcept;
    // Queues a line for the Convolver log under control_, skipping a repeat
    // of the line this instance queued last, as hosts restart plug-ins often;
    // write_log() writes the queue (host_log) after control_ is released, so
    // file access never holds up the host's other control calls. CI-87:
    // one write_log() at a time (log_writing_), from taking the queue to
    // writing its last line, so a call that returns has every line queued
    // before it in the file, also when another thread (the estimator's) took
    // the queue first.
    void log(const std::string&, bool problem = true) noexcept;
    void write_log() noexcept;
    // DIAG-1, under control_: takes the processor's fault counts into
    // filter_ and queues their explanation for the log, with what the last
    // refused call held (ROBUST-16) and any skipped blocks
    // (observe_skipped()). True if there were new faults, so the status has
    // changed; a caller that writes the log only then also checks unlogged_.
    bool observe_faults() noexcept;
    // ROBUST-16, under control_: queues a line for each kind of skipped
    // block (skipped_) not yet logged: at once the first time, then at most
    // every skipped_log_interval, or whenever `now` (activation and
    // deactivation), so a lasting condition cannot fill the log.
    void observe_skipped(bool now) noexcept;
    // Under control_, after every load, rejection and activation: the audio
    // thread must not show Fault over a load failure (failure_shown()).
    void hold_fault_signal() const noexcept;
    // PLUG-27: while the host plays, confirms the filter it plays
    // (HostFilter::confirm()) and holds the fault signal to match. Under control_.
    void confirm_playing();
    // Audio thread: writes Fault to the Status parameter for new faults.
    void signal_faults(HostProcessor*, Steinberg::Vst::ProcessData&) noexcept;
    Steinberg::tresult arrange(Steinberg::Vst::SpeakerArrangement*, Steinberg::int32,
                               Steinberg::Vst::SpeakerArrangement*, Steinberg::int32);
    HostStatusLine status_locked() const;
    Steinberg::tresult load_state(Steinberg::IBStream*);
    Steinberg::tresult activate(Steinberg::TBool);
    HostLayout layout() const;
    std::optional<HostLayout> known_layout() const;
    template <class T>
    bool segment(HostProcessor&, Steinberg::Vst::ProcessData&, Steinberg::int32,
                 Steinberg::int32) noexcept;
    void mark_silence(Steinberg::Vst::ProcessData&) noexcept;
    // VST3-4, under control_: a Latency chosen in the controller or restored.
    // While active, a processor with it replaces the running one at once
    // (VST3-16); if it cannot be built, the running one keeps playing and the
    // log says why. Never throws.
    void choose_latency(std::size_t frames) noexcept;
    // PLUG-10, under control_: a Gain mode chosen in the controller or
    // restored. Estimated plays the Clip-safe figure until the filter's
    // estimate is found (PLUG-74: on estimator_'s thread, unless the cache
    // has it) and, while active, then ramps the playing filter to it in
    // place (HostProcessor::update_gains). If finding it fails, Estimated
    // keeps the Clip-safe figure and the log says why. Never throws.
    void choose_gain_mode(GainMode) noexcept;
    // PLUG-74, on estimator_'s thread: the estimate it found (or why not) for
    // the filter `found` names, given to the playing filter in place if that
    // filter still waits for it in Estimated, and logged. The controller
    // reads the processor again at its next call (the Bridge is marked).
    void estimate_ready(const HostEstimateFound& found, const std::string& why) noexcept;
    // PLUG-74, under control_: starts estimator_'s search the accepted
    // filter wants, if any; logs why the estimate could not be found when no
    // thread could start and finding it in place failed too.
    void search_estimate() noexcept;
    // The newest processor (null while inactive), which control calls use
    // under control_; process() may still play the one it replaced until its
    // next block (playing_).
    HostProcessor* host() const noexcept {
        return playing_.newest();
    }
    // PLUG-39 step 6: under control_, after every change to the newest
    // processor or the accepted filter, the one place that writes the latency
    // and tail the host reads, from host() or, with none, filter_. Before the
    // host is notified, so it reads at once what the next block uses.
    void publish_timing() noexcept;
    // control_, held for this object's lifetime. Taking it first frees the
    // replaced processors neither process() nor setProcessing() still
    // holds, so a processor a new Latency replaced lives until the first
    // control call after its reader lets go. Only deactivation waits for a
    // callback the host is still running (PlayingProcessor::clear()).
    struct Locked {
        explicit Locked(Processor& p) : lock(p.control_) {
            p.playing_.reclaim();
        }
        std::lock_guard<std::mutex> lock;
    };
    // What a filter that does not suit the host means for a request of this
    // kind (HostLoadCheck), under control_: a file chosen in the window,
    // state the host restores (setState), or state the host says
    // (IStreamAttributes) is a project being restored.
    HostLoadCheck load_check(HostRequestKind) const noexcept;
    // VST3-3: the common step of setState and a chosen file, under control_.
    // Loads `next` as `request.kind` and applies what HostFilter::load()
    // returns (HostChange): restored state's bypass and settings, or a
    // chosen .vstpreset's Gain, Mix and Latency when it holds them (PLUG-26).
    // Returns the settings it applied. Throws if it is refused, which
    // HostFilter has recorded.
    std::optional<HostSettings> install(HostState next, const HostRequest&);
    // Under control_, after a refused request: a failed first load plays
    // silence, and the log says why.
    void refused() noexcept;
    // VST3-3, a file the window chose: reads the filter file at `path` (UTF-8) for
    // the host's rate and channels, as convolver-preset does, and loads it
    // as a state restore would; PLUG-26: or a Convolver .vstpreset
    // (read_chosen_file()). True if it was accepted. `settings` receives the
    // settings an accepted preset applied, or none.
    bool load_file(std::string_view path, std::optional<HostSettings>& settings);
    // load_file()'s reading and install(): false after recording why the
    // file was refused; throws when install() refuses it, or when memory runs
    // out.
    bool install_chosen(const std::string& path, std::optional<HostSettings>& settings);
    // VST3-3, under control_: what the window's report says besides the
    // HostFilter (view() builds it). The window looks for unexplained faults
    // at most every report_fault_interval, so an open window does not log a
    // line twice a second, as in the Audio Unit.
    HostReportFacts report_facts() const;
    PairView view_locked(std::uint64_t report_shown);
    bool observe_faults_if_due(bool only_if_due);
    // PLUG-33: whether the window can choose filter files here (a reader
    // and a window on this system), for the report and the Status text.
    bool chooses_files() const noexcept;
    static constexpr std::chrono::seconds report_fault_interval{10};
    std::chrono::steady_clock::time_point report_faults_at_{};
    const detail::SoundFiles* files_ = nullptr; // The reader, or none.
    std::mutex control_;
    HostFilter filter_{max_bus_channels}; // The shared adapter contract's control side.
    HostReportCount report_count_;        // PERF-64, under control_: view()'s.
    // PLUG-39 step 3 (VST3-16): the processor the audio side plays. The
    // control side offers a replacement and returns; process() and
    // setProcessing(), which hosts may call on different threads, each
    // adopt the newest offer at their next call, holding it in their own
    // mark for the length of that call; a later control call (Locked) frees
    // a replaced one that neither holds.
    enum Reader : std::size_t { processing_reader, starting_reader, readers };
    PlayingProcessor<HostProcessor, readers> playing_;
    std::atomic<bool> bypass_{false};
    // PLUG-22: Bypass as the Status and the report show it: the audio
    // thread's value, or the controller's when it told the processor first
    // (show_bypass()).
    std::atomic<bool> shown_bypass_{false};
    // VST3-4: Gain and Mix as process() last received them (or a state
    // restored), and the chosen Latency in frames.
    std::atomic<double> gain_db_{0}, mix_{1};
    std::atomic<std::size_t> latency_{default_host_latency};
    // PLUG-10: the Gain mode the audio thread plays (choose_gain_mode()).
    std::atomic<GainMode> gain_mode_{GainMode::set};
    static_assert(std::atomic<GainMode>::is_always_lock_free);
    // What getLatencySamples() and getTailSamples() read without control_,
    // written only by publish_timing(): the newest processor's latency,
    // `inactive` with none (0 is a latency since PERF-2), and its tail, or
    // with none the accepted filter's.
    static constexpr std::size_t inactive = std::numeric_limits<std::size_t>::max();
    std::atomic<std::size_t> active_latency_{inactive};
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
    // fault counts, which otherwise left Status and the log as in a good
    // run. Written by the audio thread (relaxed, never reset), read on the
    // control side.
    struct Skipped {
        // Refused with no processor to count it: audio while inactive.
        std::atomic<std::uint64_t> inactive{0};
        // Played: no input (the bus switched off, absent or a channel
        // without a buffer), so the filter heard silence there.
        std::atomic<std::uint64_t> no_input{0};
        // Played: nowhere to write some or all of the output.
        std::atomic<std::uint64_t> no_output{0};
        static void count(std::atomic<std::uint64_t>& n) noexcept {
            n.fetch_add(1, std::memory_order_relaxed);
        }
    };
    Skipped skipped_;
    // The last refused call: why (refused_shape or refused_channels; 0
    // before one), its frames and the largest block set up then, and its
    // buses' channels.
    enum Refusal : std::int32_t { refused_shape = 1, refused_channels = 2 };
    std::atomic<std::int32_t> refusal_{0}, refused_frames_{0}, refused_largest_{0},
        refused_inputs_{0}, refused_outputs_{0};
    // Under control_: skipped_'s counts as last logged, and when.
    std::array<std::uint64_t, 3> skipped_logged_{};
    std::array<std::chrono::steady_clock::time_point, 3> skipped_logged_at_{};
    static constexpr std::chrono::minutes skipped_log_interval{5};
    // Audio thread: counts a call refused before it played, as a fault
    // with a processor and as a skipped block without one.
    void refuse_block(HostProcessor*, const Steinberg::Vst::ProcessData&,
                      Refusal = refused_shape) noexcept;
    // Audio thread: counts a call with no input or nowhere for its output.
    void count_missing_buffers(const Steinberg::Vst::ProcessData&) noexcept;
    int inputs_ = 2, outputs_ = 2;
    Steinberg::Vst::SpeakerArrangement input_arrangement_ = Steinberg::Vst::SpeakerArr::kStereo,
                                       output_arrangement_ = Steinberg::Vst::SpeakerArr::kStereo;
    bool active_ = false;
    // PLUG-39 step 2: when the host has settled its rate and buses. A start
    // binds them while they stay the same (setupProcessing alone is not
    // binding), and restored state is refused for not suiting them only once
    // process() has played audio with them: until then the host may still be
    // changing its buses (REAPER starts the plug-in on stereo buses before it
    // restores a project and gives it the track's). Under control_, except
    // played(), which process() calls.
    HostSettling settling_{HostBinding::activation};
    // VST3-26, under control_: PairView::generation. PairView::restored_at.
    std::uint64_t generation_ = 0;
    std::atomic<std::uint64_t> restored_at_{0};
    std::shared_ptr<Bridge> bridge_;
    std::uint64_t bridge_key_ = 0;
    // VST3-27: the connection number of the controller's latest request; 0
    // before one came.
    std::atomic<std::uint64_t> pair_connection_{0};
    bool layout_refusal_logged_ = false; // Declined layouts are logged once per instance.
    std::string logged_;                 // The last line log() queued.
    std::vector<std::pair<std::string, bool>> unlogged_; // Lines and whether each is a problem.
    // CI-87: held by write_log() alone, never with control_ held nor on the
    // audio thread; it takes control_ inside, only to take the queue.
    std::mutex log_writing_;
    const std::string tag_; // "VST3 #n": this instance in the Convolver log.
    // PLUG-74: Estimated's noise estimate, found on a thread of its own
    // after a restore or a Gain-mode choice (search_estimate()), so neither
    // setState nor the controller's thread waits for it; estimate_ready()
    // takes it. Last, so it goes first; stopped at terminate() and in the
    // destructor before the Bridge goes, which estimate_ready() marks.
    HostEstimator estimator_{[this](const HostEstimateFound& found, const std::string& why) {
        estimate_ready(found, why);
    }};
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
// undoes the host's newer value. Every host callback comes from a call on the
// UI thread (the thread that initialized the controller).
class Controller final : public Steinberg::Vst::EditController,
                         public Steinberg::Vst::IParameterFunctionName {
  public:
    static Steinberg::FUnknown* create(void*) {
        return static_cast<Steinberg::Vst::IEditController*>(new Controller);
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
    // Copy diagnostics: the report's text and this instance's recent log
    // lines. Reads the log file: on the window's thread only.
    std::string diagnostics();
    // Has the processor load the filter file at `path` (UTF-8); false if it
    // refused it, or the controller is unpaired. An accepted file changes the
    // component state without a parameter change, so the host is told the
    // project changed (IComponentHandler2::setDirty); a host without setDirty
    // is shown an edit of Latency that keeps its value instead (VST3-17).
    bool load_file(const std::string& path);
    // IParameterFunctionName: Mix is the kDryWetMix parameter.
    Steinberg::tresult PLUGIN_API getParameterIDFromFunctionName(Steinberg::Vst::UnitID,
                                                                 Steinberg::FIDString,
                                                                 Steinberg::Vst::ParamID&) override;

    OBJ_METHODS(Controller, EditController)
    DEFINE_INTERFACES
    DEF_INTERFACE(IParameterFunctionName)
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
    // VST3-29: what a restore sets while unpaired.
    struct RestoredSettings {
        HostSettings settings;
        bool bypass = false;
    };
    Steinberg::tresult adopt_restore(const RestoredSettings&);
    // What refresh() tells the host (restartComponent). Everything: values
    // that changed (kParamValuesChanged) and a new latency (kLatencyChanged).
    // Latency: setComponentState leaves the values to the host, which reads
    // them after it. Nothing: inside a host's read (getParamNormalized,
    // VST3-31); a new latency is then told by the next refresh on the UI
    // thread.
    enum class Announce { everything, latency, nothing };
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
    // A Latency or Gain mode chosen while unpaired, with when and on which
    // connection it was chosen: sent once paired if it counts. One record
    // (VST3-30), so taking or dropping the choice takes or drops when it was
    // made too.
    template <class Value> struct Unsent {
        Value value;
        Made made;
    };
    std::optional<Unsent<std::size_t>> unsent_latency_;
    std::optional<Unsent<GainMode>> unsent_gain_mode_;
    // Gain, Mix or Bypass the host set while unpaired: kept by the first read
    // after pairing if it counts, then cleared.
    Made gain_edit_, mix_edit_, bypass_edit_;
    // VST3-32 (pre-1.0 review of 0.19.21): what the controller learned from
    // the processor it is paired with, on the UI thread. One record, started
    // afresh at each pairing (finish_pairing()), so nothing read from one
    // processor is taken for another's after a reconnection.
    struct Paired {
        // The processor's generation when it was last read.
        std::uint64_t generation = 0;
        // The latency the host was last asked to read (none before the
        // first read after pairing, which only records it).
        std::optional<std::uint32_t> latency_told;
        // What a parameter read (Announce::nothing) found and has not told
        // the host: values (kParamValuesChanged; VST3-31) or a new latency
        // (kLatencyChanged). The next call that may tell it does.
        bool values_untold = false, latency_untold = false;
        bool untold() const noexcept {
            return values_untold || latency_untold;
        }
    };
    Paired paired_;
    // VST3-32, under bridge_lock_: a pair_message accepted off the UI thread
    // left the rest of pairing (the name and choices sent, the first read)
    // to the next call on the UI thread.
    bool pairing_unfinished_ = false;
    // restart(), on the UI thread.
    bool restarting_ = false;
    Steinberg::int32 restart_waiting_ = 0;
    // The host may restore state (and so refresh) on another thread than the
    // one reading parameter text.
    std::mutex status_lock_;
    // VST3-3, under status_lock_: the report read last, from which the
    // Status text and Copy diagnostics come (PLUG-39 step 5), and its log tag.
    std::optional<HostReport> report_;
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
