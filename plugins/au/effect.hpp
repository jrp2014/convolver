// SPDX-License-Identifier: GPL-2.0-or-later
// The Audio Unit (AUv2 effect) adapter. This source is GPL-2.0-or-later like
// the rest of Convolver; the built component, which includes Apple's
// Apache-2.0 AudioUnitSDK, is distributed under GPL-3.0-or-later (NOTICE.txt).
#pragma once
#include "convolver/host.hpp"
#include "convolver_identities.hpp"
#include "host_instance.hpp"
#include "host_report.hpp"
#include "host_skipped.hpp"
#include "view_properties.hpp"
#include <AudioUnitSDK/AUBase.h>
#include <AudioUnitSDK/ComponentBase.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace convolver::au {
inline constexpr UInt32 max_channels = identity::max_channels;
// DIAG-1: the read-only Status parameter, an indexed HostStatus whose current
// value reads (kAudioUnitProperty_ParameterStringFromValue) as the unit's
// HostStatusLine. AUBase::SaveState writes its value with the other
// parameters, but RestoreState ignores it, so it never comes back.
// Its ID comes from plugins/identities.json; never change it.
inline constexpr AudioUnitParameterID status_parameter = identity::au_status_parameter_id;
// AU-7: PLUG-10's settings as global parameters, saved by AUBase::SaveState
// with ClassInfo and restored by RestoreState (docs/develop/plugin-contract.md#settings):
// Gain in dB (min_gain_db to max_gain_db), Mix in percent, and Latency, an
// index into host_latencies (see request_latency). IDs from
// plugins/identities.json; never change them.
inline constexpr AudioUnitParameterID gain_parameter = identity::au_gain_parameter_id;
inline constexpr AudioUnitParameterID mix_parameter = identity::au_mix_parameter_id;
inline constexpr AudioUnitParameterID latency_parameter = identity::au_latency_parameter_id;
// PLUG-10: Gain mode, an index of GainMode (Manual, Estimated, Clip-safe), ID
// 1002 (jrp, 12 November 2026). Logged on the Latency queue, as Latency is
// (request_level()); Render plays the mode it holds.
inline constexpr AudioUnitParameterID gain_mode_parameter = identity::au_gain_mode_parameter_id;
// EDGE-4: Filter Slot, 0 to 7 for a bank's filters A to H, 1005 (jrp, 26 and 28
// December 2026). The saved state records which filter plays, so its value in
// AUBase's "data" is not read back. HostInstance::asked_slot() holds it.
inline constexpr AudioUnitParameterID filter_slot_parameter = identity::au_filter_slot_parameter_id;
// jrp, 28 December 2026: Match loudness (EDGE-14), logged as Gain mode is, Width
// in percent (EDGE-26) and Report filter delay (EDGE-13), applied as Latency is.
inline constexpr AudioUnitParameterID match_loudness_parameter =
    identity::au_match_loudness_parameter_id;
inline constexpr AudioUnitParameterID width_parameter = identity::au_width_parameter_id;
inline constexpr AudioUnitParameterValue max_width_percent =
    static_cast<AudioUnitParameterValue>(100 * max_width);
inline constexpr AudioUnitParameterID report_filter_delay_parameter =
    identity::au_report_filter_delay_parameter_id;
// The value of a tick box: on above half, and off if it is not a number.
inline bool ticked(AudioUnitParameterValue value) noexcept {
    return value > .5f;
}
inline constexpr AudioUnitParameterValue default_latency_index = 0;
// A Gain mode value (an index) as a GainMode: rounded, within range, and Set
// if it is not a number.
inline GainMode gain_mode_at(AudioUnitParameterValue value) noexcept {
    if (std::isnan(value))
        return GainMode::set;
    const auto last = static_cast<AudioUnitParameterValue>(gain_mode_count - 1);
    return static_cast<GainMode>(
        static_cast<int>(std::clamp<AudioUnitParameterValue>(std::round(value), 0, last)));
}
static_assert(host_latencies[0] == default_host_latency);
// PERF-2: SaveState also writes the Latency in frames under this ClassInfo
// key, so that a later change to the menu cannot change a saved Latency.
// State without it was saved before 0 frames led the menu; RestoreState
// reads its Latency position in the earlier menu (64 to 4096 frames).
inline constexpr std::string_view latency_frames_key = "convolver-latency-frames";
// The global parameters in the order GetParameterList gives them, which
// RestoreState also notifies.
inline constexpr std::array<AudioUnitParameterID, 9> parameter_order{
    gain_parameter,    gain_mode_parameter,           mix_parameter,
    latency_parameter, filter_slot_parameter,         match_loudness_parameter,
    width_parameter,   report_filter_delay_parameter, status_parameter};

// For the tests only, never offered to hosts as a feature: a custom global
// property (custom IDs start at 64000) giving the PLUG-8 failure record, which
// a host sees only as an OSStatus and the system log. Not a stable interface;
// it may change any time. The message's parts are each cut to fit.
inline constexpr AudioUnitPropertyID test_failure_property = 64800;
struct TestFailure {
    UInt32 present = 0, kind = 0, source = 0, silent = 0;
    UInt64 request = 0;
    SInt32 sample_rate = 0;
    UInt32 inputs = 0, outputs = 0;
    char problem[2048] = {}, cause[4096] = {}, fix[2048] = {}, note[2048] = {};
};

// For the tests only: when set, a load (RestoreState or a chosen file) calls
// it while holding the control lock, before preparing the filter, so that
// au.editor can hold a load open and check that the window's report read
// does not wait for it. Null in the component; set it only while no unit
// is loading.
inline void (*load_started_for_tests)() noexcept = nullptr;
// PERF-26, for tests: SaveState calls it after taking its snapshot and
// releasing the lock, before encoding.
inline void (*saving_for_tests)() noexcept = nullptr;
// For the tests only (AU-13): when 1, 2 or 3, creating the Latency work's
// semaphore, serial queue or dispatch source fails as if out of memory, so
// au.adapter can check that the unit then fails to open cleanly. 0 in the
// component.
inline int latency_queue_failure_for_tests = 0;
// For the tests only (AU-14, from jrp's reviews of db54160 and 5f47ecb): a
// witness that a unit's Latency work has finished, in place of a sleep. Each
// unit numbers its requests (wake()) from 1. When set, a unit
// calls this with itself and `requested` after each request (`done` 0), on
// the requesting thread, and with `done` at the end of each run of its work
// (logged, the host told), the newest number that run had seen when it
// began (`requested` 0), on the work's queue. A test that waits until a
// unit's `done` reaches the `requested` of its change knows that a run of
// that unit's work that saw the change has finished. Null in the component;
// change it only while no unit's Latency work is running.
inline void (*latency_progress_for_tests)(AudioComponentInstance unit, std::uint64_t requested,
                                          std::uint64_t done) noexcept = nullptr;
// For the tests only (PLUG-21): when set, each run of a unit's Latency work
// calls it first, on the work's queue, so that au.adapter can hold a run;
// and closing a unit calls the second once it has cancelled the work and
// before it waits for a run in progress, so that the test releases a held
// run only after closing has reached that point. Null in the component;
// change them only while no unit's Latency work is running.
inline void (*latency_started_for_tests)(AudioComponentInstance unit) noexcept = nullptr;
inline void (*latency_closing_for_tests)(AudioComponentInstance unit) noexcept = nullptr;
// For the tests only (AU-16): when set, each run of a unit's Latency work
// calls it at the end of the part that holds the control lock, after it has
// shown any bypass change, on the work's queue, so that au.adapter can
// switch bypass while the lock is taken and only a later run can show it.
// Null in the component; change it only while no unit's Latency work is
// running.
inline void (*latency_locked_for_tests)(AudioComponentInstance unit) noexcept = nullptr;
// For the tests only (ROBUST-8): when set, the Latency work calls it before
// it builds the processor for a new Latency, on the work's queue, holding
// the control lock, and a restore that brings a new Latency calls it too,
// on its own thread (PERF-72); throwing from it makes that preparation fail
// as if memory ran out. Null in the component; change it only while no unit's
// Latency work is running.
inline void (*latency_preparation_for_tests)() = nullptr;
// For the tests only (PERF-72, jrp's review of PR 696): a restore calls it
// just after it offers the processor built for its Latency, holding the
// control lock, while Render may already play that processor. Null in the
// component.
inline void (*offered_for_tests)() = nullptr;
// For the tests only (AU-23): when set, notify_status() calls it first, on
// the calling thread, so that au.adapter can have another call take the
// control lock just after a call that only tried it (the bypass) let it go.
// Null in the component; change it only while no unit is in use.
inline void (*status_notifying_for_tests)(AudioComponentInstance unit) noexcept = nullptr;
// For the tests only (AU-23): when set, stream_layout(), which reads AUBase's
// stream formats for a layout, calls it first, on the reading thread, so that
// au.adapter can check that they are read only on the thread that sets them. Null in the component;
// change it only while no unit is in use.
inline void (*stream_formats_read_for_tests)(AudioComponentInstance unit) noexcept = nullptr;

// One input bus and one output bus, 1 to 16 channels each (counts may differ),
// following the shared adapter contract
// (docs/develop/plugin-contract.md).
//
// Derived from AUBase rather than AUEffectBase on purpose: AUEffectBase's
// bypass copies input to output, skipping Convolver's latency-aligned dry
// path and 1.33 ms ramp, and does not handle unequal channel counts. Here
// the bypass property only stores a flag; Render applies it through
// HostProcessor::set_bypass.
//
// Threads: properties, state and initialization on the host's control
// threads, serialized by the control lock; Render on one audio thread. The host
// does not render while it initializes or uninitializes the unit.
class Effect final : public ausdk::AUBase {
  public:
    explicit Effect(AudioComponentInstance);
    // AU-23: AUBase creates the buses after the constructor
    // (PostConstructorInternal()), so the formats are copied here.
    void PostConstructor() override;
    ~Effect() override;
    Effect(const Effect&) = delete;
    Effect& operator=(const Effect&) = delete;

    OSStatus Initialize() override;
    void Cleanup() override;
    OSStatus Reset(AudioUnitScope, AudioUnitElement) override;

    OSStatus GetPropertyInfo(AudioUnitPropertyID, AudioUnitScope, AudioUnitElement, UInt32&,
                             bool&) override;
    OSStatus GetProperty(AudioUnitPropertyID, AudioUnitScope, AudioUnitElement, void*) override;
    OSStatus SetProperty(AudioUnitPropertyID, AudioUnitScope, AudioUnitElement, const void*,
                         UInt32) override;
    // AU-21: AUBase tells listeners that a custom property was set, on the
    // host's calling thread; for load_property set off the main thread
    // that notice goes through tell_listeners() instead.
    void PropertyChanged(AudioUnitPropertyID, AudioUnitScope, AudioUnitElement) override;
    // Settings first, Status last, as generic host views list them.
    OSStatus GetParameterList(AudioUnitScope, AudioUnitParameterID*, UInt32&) override;
    OSStatus GetParameterInfo(AudioUnitScope, AudioUnitParameterID,
                              AudioUnitParameterInfo&) override;
    OSStatus GetParameterValueStrings(AudioUnitScope, AudioUnitParameterID, CFArrayRef*) override;
    OSStatus GetParameter(AudioUnitParameterID, AudioUnitScope, AudioUnitElement,
                          AudioUnitParameterValue&) AUSDK_RTSAFE override;
    // The Status parameter is read-only: a host's write is ignored. Gain, Mix
    // and Latency are stored within their ranges; Render hands Gain and Mix to
    // the processor, and a new Latency is applied as request_latency says.
    OSStatus SetParameter(AudioUnitParameterID, AudioUnitScope, AudioUnitElement,
                          AudioUnitParameterValue, UInt32) AUSDK_RTSAFE override;

    bool StreamFormatWritable(AudioUnitScope, AudioUnitElement) override;
    bool ValidFormat(AudioUnitScope, AudioUnitElement, const AudioStreamBasicDescription&) override;
    OSStatus ChangeStreamFormat(AudioUnitScope, AudioUnitElement,
                                const AudioStreamBasicDescription&,
                                const AudioStreamBasicDescription&) override;
    UInt32 SupportedNumChannels(const AUChannelInfo**) override;
    [[nodiscard]] bool CanScheduleParameters() const noexcept AUSDK_RTSAFE override {
        return false;
    }

    // In seconds, as Audio Units report them: frames / sample rate. The
    // latency is the newest processor's, or uninitialized the chosen one, with
    // the filter's own delay while that is reported (EDGE-13).
    Float64 GetLatency() noexcept AUSDK_RTSAFE override;
    Float64 GetTailTime() noexcept AUSDK_RTSAFE override;
    bool SupportsTail() noexcept AUSDK_RTSAFE override {
        return true;
    }

    // ClassInfo: Apple's standard keys plus the encoded host state under
    // presets::au_state_key, as the .aupreset files from convolver-preset hold.
    OSStatus SaveState(CFPropertyListRef*) override;
    OSStatus RestoreState(CFPropertyListRef) override;

    OSStatus Render(AudioUnitRenderActionFlags&, const AudioTimeStamp&,
                    UInt32) noexcept AUSDK_RTSAFE override;
    // ROBUST-17: the component's Render method (EffectLookup), in place of
    // the SDK's: it calls AUBase::DoRender as the SDK's does, and counts a
    // render DoRender refuses before Render runs, which the unit sees nowhere
    // else (its own render notification reaches it only once a render has
    // passed those checks). `self` is the component instance.
    static OSStatus render_entry(void* self, AudioUnitRenderActionFlags*, const AudioTimeStamp*,
                                 UInt32 bus, UInt32 frames, AudioBufferList*) noexcept AUSDK_RTSAFE;

    // AU-7: the settings the parameters hold, within their ranges.
    HostSettings settings();
    // AU-6: the editor report, after explaining any new faults (PLUG-9).
    HostReport report();
    // PERF-64: what report() does first, then the report's count
    // (report_count_property), without building it.
    std::uint64_t report_count();
    // PLUG-10, for the window (meters_property): the playing processor's
    // output meters, nullopt while none plays, or `busy` set while a load or
    // the Latency work holds the control lock (the window keeps what it
    // read last); and its Clear Peaks, false when busy.
    std::optional<HostMeters> meters(bool& busy);
    bool reset_meters();
    // EDGE-20: edit_outputs_property; false when it was refused.
    bool edit_outputs(const OutputEdit&);
    // save_aligned_copy_property: false when it was refused, and why.
    bool save_aligned_copy(const std::string& path);
    Advice copy_refused();
    // EDGE-14: manual_level_property.
    void choose_manual(const ManualLevel&) noexcept;
    // EDGE-4: edit_comparison_property; false when it was refused.
    bool edit_comparison(const ComparisonEdit&);
    // EDGE-2 step 7, for the window (response_state_property): the playing
    // filter's response, nullopt while the control lock is held.
    std::optional<ResponseAnalysis::Answer> response();

  private:
    // AU-23: AUBase's stream formats as a layout. AUBase stores them
    // unguarded, so this is read only where nothing else can set them
    // (PostConstructor) or on the thread that sets them (ChangeStreamFormat).
    HostLayout stream_layout();
    std::optional<HostLayout> known_layout();
    // Records a load that failed before it reached HostFilter (unreadable or
    // foreign state, or a file that could not be read), as HostFilter::load
    // records its own rejections; then, outside the lock, logs the faults
    // counted before it (observe_faults()) and the refusal, and notifies.
    void reject(HostFailureKind, const Advice& why, const HostRequest& = {},
                const Configuration* carried = nullptr,
                const std::optional<HostLayout>& host = std::nullopt);
    // Under the control lock, after a request failed: marks it failed
    // (HostFilter::fail_request(), in case it could not be recorded), so
    // that a failed first load plays silence rather than the unfiltered
    // input; uninitialized, a failed filter's tail is 0. Returns
    // publish_timing()'s answer, for the caller to notify after the lock.
    bool silence_failed_first_load() noexcept;
    // The settings as a saved state holds them.
    using SavedSettings = std::vector<std::pair<AudioUnitParameterID, AudioUnitParameterValue>>;
    // The settings `saved` holds, over the present ones for any it leaves
    // out, each within its range as store() keeps it; none when it holds
    // none of Gain, Mix, Latency and Gain mode. Under the control lock.
    std::optional<HostSettings> saved_settings(const SavedSettings& saved);
    // The common step of RestoreState and a chosen file: loads `next` as
    // `request.kind`, then logs and notifies outside the lock. The settings
    // the request holds (`saved` from a restored state, or a chosen preset's
    // in `next`) are applied if it is accepted. Returns whether it was.
    bool install(HostState next, const HostRequest&, const SavedSettings* saved,
                 bool settings_unreadable);
    // AU-6: a filter file chosen in the window (load_property); PLUG-26: or
    // a Convolver .vstpreset, whose settings apply too.
    // `reloaded`: reload_property; `beside`: compare_property.
    OSStatus load_file(const std::string& path, bool reloaded, bool beside);
    // EDGE-4: Filter Slot's value.
    std::uint32_t shown_slot() const noexcept {
        return core_.asked_slot().value_or(0);
    }
    // Outside the lock, after an accepted load or an edit of the comparison:
    // Filter Slot's names, and its value if it is no longer `before`.
    void slots_changed(std::uint32_t before) noexcept;
    void tell_parameter(AudioUnitParameterID) noexcept;
    // Tells parameter listeners that Gain, Mix and Latency (and Status) may
    // have new values, after a restored state or a chosen preset set them.
    void settings_changed() noexcept;
    // RestoreState's checks and decoding, before anything changes: false
    // after recording why the state was refused (reject()).
    bool read_state(CFPropertyListRef, HostState& next, std::optional<SavedSettings>& saved,
                    bool& settings_unreadable);
    // ROBUST-7: a request that failed before its failure could be recorded
    // (memory ran out building the message) still fails a first load, as
    // silence_failed_first_load() says; then notifies. Takes the control lock.
    void fail_unrecorded() noexcept;
    void timing_changed() noexcept;
    // AU-17: tells the host's property listeners about the unit's own
    // changes (the `notice_*` bits), on the main thread. AUBase keeps its
    // listeners in a plain vector that hosts change on their main thread
    // without a lock, so a call from any other thread (the Latency queue)
    // is handed to the main queue, as the JUCE Audio Unit wrapper does.
    // AU-21: a chosen file's notices go the same way (its ClassInfo and
    // present preset, and AUBase's own notice that load_property was set),
    // since the host may set that property off the main thread (an
    // out-of-process host's XPC queue).
    static constexpr std::uintptr_t notice_latency = 1, notice_tail = 2, notice_report = 4,
                                    notice_class_info = 8, notice_present_preset = 16,
                                    notice_load = 32, notice_slot_names = 64;
    static constexpr std::array<std::pair<AudioUnitPropertyID, std::uintptr_t>, 6> told_on_main{
        {{kAudioUnitProperty_Latency, notice_latency},
         {kAudioUnitProperty_TailTime, notice_tail},
         {report_property, notice_report},
         {kAudioUnitProperty_ClassInfo, notice_class_info},
         {kAudioUnitProperty_PresentPreset, notice_present_preset},
         {load_property, notice_load}}};
    void tell_listeners(std::uintptr_t notices) noexcept;
    void deliver_notices(std::uintptr_t notices) noexcept;
    // ROBUST-19: writes a line to the Convolver log (HostLines::add(),
    // a string or a callable that builds one, skipping a repeat of the line
    // this instance logged last, as hosts restart plug-ins often), with the
    // lines queued before it. Outside the control lock.
    template <class Text> void log(Text&& line, bool problem = true) noexcept {
        core_.lines.add(std::forward<Text>(line), problem);
        core_.write_log();
    }
    // Under the control lock, after the control side changes anything: publishes
    // a new diagnostics snapshot and the Status value (the HostFilter call
    // that changed a failure has held Render's Fault signal to match);
    // notify_status() then tells listeners, outside the lock, as they may
    // call back into the unit.
    void update_status() noexcept;
    // AU-23: `wait` only on the Latency work's queue, the one control thread
    // that may wait for the lock; elsewhere it is only tried, and the Latency
    // work asked to finish what it could not.
    void notify_status(bool wait = false) noexcept;
    // PLUG-39 step 4a: what the Status and the window's report show, taken
    // under the control lock by update_status() whenever the control side changes
    // something, and combined, each time either is read, with the values
    // that change without it (Gain, Mix, bypass, latency and tail). The
    // HostFilter is a copy that shares the accepted filter, immutable (jrp,
    // 20 November 2026), so it costs no copy of the filter and stays whole
    // after a replacement. Published whole under `diagnostics_lock_`, which
    // guards only the pointer: a reader never waits for a load, and Render
    // never touches it, so its allocation, lock and final release stay off
    // the audio thread.
    struct Diagnostics {
        HostFilter filter;
        std::optional<HostLayout> host; // known_layout() when taken.
        bool log_written = true;        // host_log_written() when taken.
        std::size_t max_frames = 0;     // GetMaxFramesPerSlice() while initialized.
        bool running = false;           // A processor while initialized (Cleanup frees it).
    };
    std::shared_ptr<const Diagnostics> diagnostics() const;
    // The Status line and the report from a snapshot and the values read now.
    HostStatusLine status_line(const Diagnostics&);
    HostReportFacts report_facts(const Diagnostics&);
    // PERF-64: the count for a snapshot's report, and the report itself
    // into `report` if not null.
    std::uint64_t publish(const Diagnostics&, HostReport* report);
    // report() and report_count(): `report` as for publish().
    std::uint64_t poll(HostReport* report);
    // DIAG-1, under the control lock: takes the processor's fault counts into
    // the filter and queues their explanation for the log
    // (HostInstance::observe_faults()), which the caller writes after the
    // lock (HostInstance::write_log()). ROBUST-17: with what the last refused
    // render held, and a line for renders while not running that
    // skipped_.take() says are due (`now`: at Initialize and Cleanup, every
    // one not yet logged). Returns whether it queued anything.
    bool observe_faults(bool now = false) noexcept;
    // AU-6, under the control lock: the snapshot the report is made from, as
    // it stands; `faults` says whether it queued an explanation of faults
    // counted since the last look. The window reads it twice a second, so
    // while faults go on it takes them in at most every ten seconds
    // (HostInstance::faults_due()), once Render's Fault is explained.
    std::shared_ptr<const Diagnostics> report_locked(bool& faults, bool& confirmed);
    // PLUG-27: when the host renders a chosen filter that awaits validation,
    // its check stands (HostFilter::confirm()) and the status is updated.
    // Under the control lock; says whether it confirmed, so the caller can
    // tell the host the Status changed.
    bool confirm_rendered() noexcept;
    // AU-7: stores a Gain, Mix, Latency or Gain mode value clamped to its
    // range; other IDs are ignored.
    void store(AudioUnitParameterID, AudioUnitParameterValue) noexcept;
    // Stores all the settings, as an accepted request applies them
    // (HostChange::settings).
    void store(const HostSettings&) noexcept;
    // PLUG-119 and EDGE-14: stores Gain, Match loudness and Gain mode, which
    // Render takes together.
    void store_level(double gain_db, bool match_loudness, GainMode) noexcept;
    // PLUG-10: a new Latency is applied only on the unit's own serial queue
    // (latency_queue_), never by the thread that chose it: SetParameter can
    // arrive on any thread, including an audio thread or inside a render
    // callback, so it only stores the value and wakes the queue (AU-12:
    // dispatch_source_merge_data: an atomic OR, then a wake-up that may make a
    // system call to ask for a thread; the open-source libdispatch neither
    // allocates nor takes a user-space lock there. Apple does not call it
    // real-time safe, which jrp accepted). RestoreState wakes it too. Uninitialized, the work makes
    // the reported latency follow the choice. Initialized, it builds a processor with the chosen
    // block size and hands it to Render, which switches at its next call: the
    // new one starts with no history, so the sound has a gap (the new latency
    // plus the filter's own delay). The host is told of the new latency and
    // tail, from the queue, and the log says what happened. A Latency
    // that cannot be built is tried again only when chosen again. A bypass
    // switched while another call held the control lock wakes the work too, with
    // its own bit of the source's data (request_status()), and such a run
    // only shows the bypass in the Status: it does not touch the Latency
    // (AU-16). DIAG-40: so does a Mix that crosses 100%, as Silent depends
    // on whether Mix lets the dry signal through; and AU-23, a status
    // notification that found the lock taken (notify_status()).
    // PLUG-10: a new Gain mode, or Match loudness (EDGE-14), wakes the queue
    // with its own bit (level_wake): the run logs it and updates the Status.
    // EDGE-13: a new Report filter delay wakes it as a new Latency does.
    // EDGE-4: so does a new Filter Slot, whether chosen while nothing renders
    // or played by Render (slot_wake): the run logs it and tells the tail.
    static constexpr std::uintptr_t latency_wake = 1, status_wake = 2, level_wake = 4,
                                    slot_wake = 8;
    void request_latency() noexcept {
        wake(latency_wake);
    }
    void request_level() noexcept {
        wake(level_wake);
    }
    void request_status() noexcept {
        wake(status_wake);
    }
    void request_slot() noexcept {
        wake(slot_wake);
    }
    void wake(std::uintptr_t why) noexcept;
    void apply_latency(std::uintptr_t wakes) noexcept; // The wakes' bits, ORed.
    // The newest processor (null while uninitialized), which control calls
    // use under the control lock; Render may still play the one it replaced
    // until its next call (HostInstance::playing).
    HostProcessor* host() const noexcept {
        return core_.host();
    }
    // PLUG-39 step 6: under the control lock, after every change to the newest
    // processor or the accepted filter, the one place that writes the latencies
    // and tail the host reads, from host() or, with none, the filter. Before the
    // host is notified, so it reads at once what the next render uses.
    // Returns whether the latency the host is told changed: uninitialized, it is the Latency
    // parameter as it is now, which a chosen file or a restore may publish
    // before the Latency queue runs, so whichever call publishes a new value
    // tells the listeners.
    bool publish_timing() noexcept;
    // The control lock (HostInstance::Locked), held for this object's
    // lifetime. Taking it first frees the replaced processors Render no
    // longer holds, so a processor a new Latency replaced lives until the
    // first control call after Render lets it go, and no call under the lock
    // waits for Render (whose input callback may call into the unit). The
    // calls that only try the lock (HostInstance::TryLocked: the window's
    // reads, the bypass and notify_status()) free them once they hold it.
    struct Locked {
        explicit Locked(Effect& e) : lock(e.core_) {}
        HostInstance::Locked lock;
    };

    // PLUG-90: the filter, the processor Render plays (PLUG-39 step 3: the
    // control side offers a replacement and returns; Render, the one reader,
    // adopts the newest offer at its next call and holds it for that call; a
    // later control call frees a replaced one Render no longer holds), when
    // the host has settled its formats (PLUG-39 step 2: an initialization
    // binds them only once audio has rendered with it; then, uninitialized,
    // they count as known while they still match: hosts may restore state
    // before they set the formats, and may initialize briefly at a
    // placeholder rate, see Cleanup), and the log lines. Under its control
    // lock (Locked), except what Render reads.
    HostInstance core_;
    // ROBUST-17: renders answered without playing the filter, counted on
    // the audio thread (relaxed, never reset) and logged by the next control
    // call (observe_faults()). A render refused while a processor exists
    // is a fault (HostProcessor::refuse_call()), shown as Audio fault as in
    // VST3 (jrp, 6 December 2026), and the last one's reason and figures are
    // kept for the log: Render's own refusals (input not connected, input
    // the host could not pull, no buffer list or more than max_channels
    // buffers) and the Audio Unit SDK's, which it answers before Render
    // (more frames than the slice, buffers that do not match the output
    // format, a bus the unit does not have, or a call without its time
    // stamp or buffer list), seen by render_entry(). A
    // render with no processor (not initialized) has nothing to count it as
    // a fault: `skipped_` counts it.
    enum RenderRefusal : std::int32_t {
        refused_unconnected = 1,
        refused_pull,
        refused_buffers,
        refused_frames,
        refused_format,
        refused_bus,
        refused_incomplete,
        refused_buffer_size, // ROBUST-21: a buffer short of the frames, or interleaved.
    };
    std::atomic<std::int32_t> render_refusal_{0}, refused_status_{0};
    std::atomic<std::uint32_t> refused_frames_{0}, refused_largest_{0}, refused_inputs_{0},
        refused_outputs_{0}, refused_bus_{0};
    // A sequence lock over the record above, with one writer, the audio
    // thread, as VST3's (AU-24): odd while the figures change.
    std::atomic<std::uint32_t> refusal_sequence_{0};
    std::uint32_t refusal_explained_ = 0; // The sequence last logged; control lock.
    detail::SkippedCalls<1> skipped_;
    // Audio thread: Render ran in the render in progress (render_entry()),
    // so an error from it is Render's own, already counted.
    bool render_reached_ = false;
    // Audio thread: counts a refused render as above, and shows Fault.
    void refuse_render(HostProcessor* host, RenderRefusal why, UInt32 frames, UInt32 inputs,
                       UInt32 outputs, OSStatus status = noErr,
                       UInt32 bus = 0) noexcept AUSDK_RTSAFE;
    // Audio thread: writes Fault to Status for new faults, unless a load
    // failure holds the signal (HostProcessor::fault_to_signal()).
    void signal_fault(HostProcessor& host) noexcept AUSDK_RTSAFE;
    std::atomic<bool> bypass_{false};
    // EDGE-23: the host's kAudioUnitProperty_OfflineRender: Render notes an
    // offline render instead of timing it.
    std::atomic<bool> offline_{false};
    // The host's Reset, which it may call from any thread, even while
    // rendering: Render performs it before its next block, as it applies
    // bypass (VST3's setProcessing does the same since ROBUST-18).
    std::atomic<bool> reset_requested_{false};
    // What GetLatency, GetTailTime and the report read without the control lock,
    // in frames, written only by publish_timing(): the newest processor's
    // latency and tail, or with none the chosen Latency (what the next
    // initialization uses) and the accepted filter's tail.
    std::atomic<std::size_t> latency_{default_host_latency};
    // EDGE-13: what the host is told: that, and the filter's own delay while it
    // is reported.
    std::atomic<std::size_t> told_latency_{default_host_latency};
    // With the rate it counts at when it is not the host's (PLUG-46): the
    // accepted filter's while no processor plays (its own tail, in its own
    // frames); 0 while a processor plays, whose tail is at the host's rate.
    std::atomic<HostTail> tail_{};
    static_assert(std::atomic<HostTail>::is_always_lock_free);
    // ROBUST-21: the output's sample rate, for what reads it without the
    // control lock (GetLatency, GetTailTime, a Latency value's name) while
    // the host may set the format (AUBase stores it unguarded). Written by
    // ChangeStreamFormat; AUBase's default until then.
    std::atomic<double> host_rate_{kAUDefaultSampleRate};
    // AU-23, under the control lock: AUBase's stream formats (stream_layout()),
    // copied by PostConstructor and by ChangeStreamFormat on the host's
    // thread, so that the Latency work and a restore on another thread never
    // read AUBase's while the host sets them.
    Advice copy_refused_{}; // The last answer of save_aligned_copy().
    HostLayout layout_{};
    // PLUG-10, under the control lock: the Gain mode the queue last applied and
    // logged. The parameter is the mode Render plays, so this record says
    // whether the queue has caught up with it (PLUG-89: LV2 keeps the same
    // record for its worker; VST3's processor is told of each change on the
    // control side and needs none).
    GainMode applied_gain_mode_ = GainMode::set;
    // The same for Match loudness and Report filter delay.
    bool applied_match_loudness_ = false, applied_report_ = false;
    // Under the control lock: those records, for settings logged another way.
    void note_applied(const HostSettings& s) noexcept {
        applied_gain_mode_ = s.gain_mode;
        applied_match_loudness_ = s.match_loudness;
        applied_report_ = s.report_filter_delay;
    }
    // store_level()'s sequence lock: odd while its writer, one at a time under
    // `level_lock_`, changes the three.
    std::mutex level_lock_;
    std::atomic<std::uint32_t> level_writes_{0};
    std::mutex report_count_lock_;
    HostReportCount report_count_; // PERF-64, under report_count_lock_.
    mutable std::mutex diagnostics_lock_;
    std::shared_ptr<const Diagnostics> diagnostics_; // Under diagnostics_lock_.
    // AU-17: hands tell_listeners() calls to the main queue through a
    // DISPATCH_SOURCE_TYPE_DATA_OR source; defined in effect.cpp. Declared,
    // made before latency_queue_ and closed after it, so the Latency work can
    // always post; a notice still pending when the unit closes is dropped.
    struct MainNotices;
    std::unique_ptr<MainNotices> main_notices_;
    // AU-12: the Latency work (request_latency()), on a serial dispatch
    // queue woken by a DISPATCH_SOURCE_TYPE_DATA_OR source; defined in
    // effect.cpp, so that no Objective-C file sees a dispatch object. Made at
    // the end of the constructor, after every member it uses, and ended in
    // the destructor, which waits for work already running.
    struct LatencyQueue;
    std::unique_ptr<LatencyQueue> latency_queue_;
    std::atomic<std::uint64_t> latency_requests_{0}; // Numbers the requests (AU-14).
};

// ROBUST-17: the component's methods, as the SDK's AUBaseLookup gives them,
// except Render, which goes through Effect::render_entry(). The bundle's
// entry point and the tests' registration both use EffectFactory.
struct EffectLookup {
    static AudioComponentMethod Lookup(SInt16 selector);
};
template <class Implementor>
class EffectFactory : public ausdk::APFactory<EffectLookup, Implementor> {};
} // namespace convolver::au
