// SPDX-License-Identifier: GPL-2.0-or-later
// The Audio Unit's parameters and properties: Gain, Mix, Latency and Status, property
// dispatch, the window's report and diagnostics, status notifications and
// the Convolver log (see effect.cpp).
#include "comparison_edit.hpp"
#include "convolver/io.hpp"
#include "core_foundation.hpp"
#include "effect.hpp"
#include "host_log.hpp"
#include "host_report_codec.hpp"
#include "host_report_text.hpp"
#include "response_codec.hpp"
#include <AudioToolbox/AudioUnitUtilities.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <dlfcn.h>
#include <optional>
#include <string>

namespace convolver::au {
namespace {
// A Latency value (an index) as a position in host_latencies: rounded,
// within range, and the default if it is not a number.
std::size_t latency_index(AudioUnitParameterValue value) noexcept {
    if (std::isnan(value))
        return static_cast<std::size_t>(default_latency_index);
    const auto last = static_cast<AudioUnitParameterValue>(host_latencies.size() - 1);
    return static_cast<std::size_t>(
        std::clamp<AudioUnitParameterValue>(std::round(value), 0, last));
}

// EDGE-4: a Filter Slot value as a slot: rounded and within range; none if it
// is not a number.
std::optional<std::uint32_t> slot_at(AudioUnitParameterValue value) noexcept {
    if (std::isnan(value))
        return std::nullopt;
    constexpr auto last = static_cast<AudioUnitParameterValue>(max_bank_slots - 1);
    return static_cast<std::uint32_t>(
        std::clamp<AudioUnitParameterValue>(std::round(value), 0, last));
}

// AU-7: a setting's value within its range, as store() keeps it; none for any
// other parameter.
std::optional<AudioUnitParameterValue> clamped(AudioUnitParameterID id,
                                               AudioUnitParameterValue value) noexcept {
    if (id == gain_parameter)
        return std::isnan(value)
                   ? 0.f
                   : std::clamp(value, static_cast<AudioUnitParameterValue>(min_gain_db),
                                static_cast<AudioUnitParameterValue>(max_gain_db));
    if (id == mix_parameter)
        return std::isnan(value) ? 100.f : std::clamp<AudioUnitParameterValue>(value, 0, 100);
    if (id == latency_parameter)
        return static_cast<AudioUnitParameterValue>(latency_index(value));
    if (id == gain_mode_parameter)
        return static_cast<AudioUnitParameterValue>(gain_mode_at(value));
    if (id == match_loudness_parameter || id == report_filter_delay_parameter)
        return ticked(value) ? 1.f : 0.f;
    if (id == width_parameter)
        return std::isnan(value) ? 100.f
                                 : std::clamp<AudioUnitParameterValue>(value, 0, max_width_percent);
    return std::nullopt;
}

// Core Foundation data holding `bytes`; null if out of memory.
CFDataRef data_of(const std::string& bytes) noexcept {
    return CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(bytes.data()),
                        static_cast<CFIndex>(bytes.size()));
}

// Gives the host a property's value, which it then releases.
OSStatus hand_over(CFTypeRef value, void* data) noexcept {
    if (!value)
        return kAudioUnitErr_InvalidPropertyValue;
    std::memcpy(data, &value, sizeof value);
    return noErr;
}

// A path from the window as the file system spells it; empty if it has none.
std::string file_path(CFStringRef text) {
    const auto most = CFStringGetMaximumSizeOfFileSystemRepresentation(text);
    if (most <= 0)
        return {};
    std::string out(static_cast<std::size_t>(most), '\0');
    if (!CFStringGetFileSystemRepresentation(text, out.data(), most))
        return {};
    out.resize(std::strlen(out.c_str()));
    return out;
}

// AU-6: the component bundle that holds the window's classes: the bundle of
// this very image, because with two Convolver builds loaded in one host the
// shared identifier may name the other one, whose classes have other names.
// Not found when the unit was registered in-process without its bundle (the
// AU tests). Worked out once and kept for the life of the process.
CFBundleRef own_bundle() {
    static const int anchor = 0;
    Dl_info info{};
    if (!dladdr(&anchor, &info) || !info.dli_fname)
        return nullptr;
    // The executable is BUNDLE/Contents/MacOS/NAME.
    cf_owned<CFURLRef> url(CFURLCreateFromFileSystemRepresentation(
        nullptr, reinterpret_cast<const UInt8*>(info.dli_fname),
        static_cast<CFIndex>(std::strlen(info.dli_fname)), false));
    for (int level = 0; level < 3 && url; ++level)
        url.reset(CFURLCreateCopyDeletingLastPathComponent(nullptr, url.get()));
    if (!url)
        return nullptr;
    cf_owned<CFBundleRef> bundle(CFBundleCreate(nullptr, url.get()));
    const auto id = bundle ? CFBundleGetIdentifier(bundle.get()) : nullptr;
    if (!id || CFStringCompare(id, CFSTR(CONVOLVER_AU_BUNDLE_ID), 0) != kCFCompareEqualTo)
        return nullptr;
    return bundle.release();
}

CFBundleRef view_bundle() {
    static const CFBundleRef bundle = own_bundle();
    return bundle;
}

} // namespace

HostSettings Effect::settings() {
    HostSettings s;
    s.gain_db = Globals()->GetParameterRT(gain_parameter);
    s.mix = Globals()->GetParameterRT(mix_parameter) / 100.0;
    s.latency = host_latencies[latency_index(Globals()->GetParameterRT(latency_parameter))];
    s.gain_mode = gain_mode_at(Globals()->GetParameterRT(gain_mode_parameter));
    s.match_loudness = ticked(Globals()->GetParameterRT(match_loudness_parameter));
    s.width = Globals()->GetParameterRT(width_parameter) / 100.0;
    s.report_filter_delay = ticked(Globals()->GetParameterRT(report_filter_delay_parameter));
    return s; // Within range: store() clamps every value.
}

void Effect::store(AudioUnitParameterID id, AudioUnitParameterValue value) noexcept {
    if (const auto v = clamped(id, value))
        static_cast<void>(Globals()->SetParameterOrError(id, *v));
}

void Effect::store_level(double gain_db, bool match_loudness, GainMode mode) noexcept {
    std::lock_guard writing(level_lock_); // Never held by Render, nor over another lock.
    const auto writes = level_writes_.load(std::memory_order_relaxed);
    level_writes_.store(writes + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    store(gain_parameter, static_cast<AudioUnitParameterValue>(gain_db));
    store(match_loudness_parameter, match_loudness ? 1 : 0);
    store(gain_mode_parameter, static_cast<AudioUnitParameterValue>(mode));
    level_writes_.store(writes + 2, std::memory_order_release);
}

void Effect::choose_manual(const ManualLevel& level) noexcept {
    store_level(level.gain_db, level.match_loudness != 0, GainMode::set);
    request_level();
    for (const auto id : {gain_parameter, match_loudness_parameter, gain_mode_parameter})
        tell_parameter(id);
}

void Effect::store(const HostSettings& s) noexcept {
    store_level(s.gain_db, s.match_loudness, s.gain_mode);
    store(width_parameter, static_cast<AudioUnitParameterValue>(s.width * 100));
    store(report_filter_delay_parameter, s.report_filter_delay ? 1 : 0);
    store(mix_parameter, static_cast<AudioUnitParameterValue>(s.mix * 100));
    // read_vst3_preset() has checked that a preset's Latency is one of them.
    if (const auto at = std::ranges::find(host_latencies, s.latency); at != host_latencies.end())
        store(latency_parameter, static_cast<AudioUnitParameterValue>(at - host_latencies.begin()));
}

std::optional<HostSettings> Effect::saved_settings(const SavedSettings& saved) {
    std::optional<HostSettings> s;
    for (const auto& [id, value] : saved) {
        const auto v = clamped(id, value);
        if (!v) // Status and unknown IDs are ignored.
            continue;
        if (!s) {
            // Settings saved before these three existed played as at their
            // defaults (jrp, 28 December 2026).
            const HostSettings defaults;
            s = settings();
            s->match_loudness = defaults.match_loudness;
            s->width = defaults.width;
            s->report_filter_delay = defaults.report_filter_delay;
        }
        if (id == gain_parameter)
            s->gain_db = *v;
        else if (id == mix_parameter)
            s->mix = *v / 100.0; // As settings() reads it, so storing it back changes nothing.
        else if (id == latency_parameter)
            s->latency = host_latencies[static_cast<std::size_t>(*v)];
        else if (id == match_loudness_parameter)
            s->match_loudness = ticked(*v);
        else if (id == width_parameter)
            s->width = *v / 100.0;
        else if (id == report_filter_delay_parameter)
            s->report_filter_delay = ticked(*v);
        else
            s->gain_mode = gain_mode_at(*v);
    }
    return s;
}

bool Effect::observe_faults(bool now) noexcept {
    bool queued = false;
    if (const auto n = skipped_.take(now)[0]) { // ROBUST-17: renders while not running.
        core_.lines.add_each([&] { return detail::not_running_line(n, false); });
        queued = true;
    }
    if (!host())
        return queued;
    queued = core_.observe_faults().any() || queued;
    std::string line;
    try {
        // ROBUST-17: what the last render refused before it played held,
        // which the shared explanation cannot know. Each record once, read
        // whole (AU-24, as VST3's): the fault count is read without ordering
        // against it, so a refusal may be explained one control call before
        // the fault line counts it.
        for (int attempt = 0; attempt < 8; ++attempt) {
            constexpr auto relaxed = std::memory_order_relaxed;
            const auto sequence = refusal_sequence_.load(std::memory_order_acquire);
            if (sequence & 1U)
                continue; // Being written.
            const auto why = render_refusal_.load(relaxed), status = refused_status_.load(relaxed);
            const auto frame_count = refused_frames_.load(relaxed),
                       largest = refused_largest_.load(relaxed),
                       inputs = refused_inputs_.load(relaxed),
                       outputs = refused_outputs_.load(relaxed), bus = refused_bus_.load(relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (refusal_sequence_.load(relaxed) != sequence)
                continue; // Written meanwhile: read the newer record.
            if (sequence == refusal_explained_)
                break; // Explained already.
            refusal_explained_ = sequence;
            const auto frames = std::to_string(frame_count);
            switch (why) {
            case refused_unconnected:
                line = "The last render it refused had no input connected: connect "
                       "Convolver's input in the host.";
                break;
            case refused_pull:
                line = "The last render it refused could not get its input: the "
                       "host's source returned error " +
                       std::to_string(status) + ".";
                break;
            case refused_buffers:
                line = inputs == 0 || outputs == 0
                           ? "The last render it refused had no input or "
                             "no output buffers from the host."
                           : "The last render it refused had " + std::to_string(inputs) +
                                 " input and " + std::to_string(outputs) +
                                 " output buffers; Convolver takes up to " +
                                 std::to_string(max_channels) + " of each.";
                break;
            case refused_frames:
                line = "The last render it refused had " + frames +
                       " frames; the host had set up slices of up to " + std::to_string(largest) +
                       ".";
                break;
            case refused_format:
                line = "The last render it refused had " + std::to_string(outputs) +
                       (outputs == 1 ? " output buffer" : " output buffers") +
                       ", or buffers too small for its " + frames +
                       " frames, for the output format the host had set.";
                break;
            case refused_bus:
                line = "The last render it refused asked for output bus " + std::to_string(bus) +
                       "; Convolver has only bus 0.";
                break;
            case refused_incomplete:
                line = "The last render it refused came without its time stamp or "
                       "buffer list.";
                break;
            case refused_buffer_size:
                line = "The last render it refused had an input or output buffer too "
                       "small for its " +
                       frames +
                       " frames, or holding more than one channel; Convolver "
                       "takes one channel in each buffer.";
                break;
            default:
                break;
            }
            break;
        }
    } catch (...) { // Out of memory for the message: the status still shows it.
    }
    if (line.empty())
        return queued;
    core_.lines.add_each(std::move(line));
    return true;
}

void Effect::update_status() noexcept {
    try {
        // PLUG-39 step 4a: one snapshot of the control side, built whole and
        // then published, so a reader never mixes two generations. Copying
        // the HostFilter shares the accepted filter rather than copying it.
        if (core_.settling.playing())     // PLUG-27: the host renders the filter.
            core_.filter.confirm(host()); // Holds Render's Fault signal to match.
        auto next = std::make_shared<const Diagnostics>(Diagnostics{
            core_.filter, known_layout(), host_log_written(),
            host() ? static_cast<std::size_t>(GetMaxFramesPerSlice()) : 0, host() != nullptr});
        // DIAG-40: Silent follows the Gain mode and Mix too (SetParameter
        // wakes this for a Mix that crosses 0% or 100%).
        const auto status = host_status_value(next->filter, next->host, settings(), bypass_.load());
        {
            std::lock_guard published(diagnostics_lock_);
            diagnostics_.swap(next);
        }
        // `next` now holds the old snapshot, released here on this control
        // thread, or later by a reader still holding it, never by Render.
        // PLUG-86: Render's Fault signal was held to match by the
        // HostFilter call that changed the failure shown.
        Globals()->SetParameter(status_parameter, static_cast<AudioUnitParameterValue>(status),
                                true);
    } catch (...) { // Out of memory: the previous snapshot and status stay.
    }
}

std::shared_ptr<const Effect::Diagnostics> Effect::diagnostics() const {
    std::lock_guard published(diagnostics_lock_);
    return diagnostics_;
}

// The Status line for the Gain, Mix and bypass set now (PLUG-10, PLUG-22),
// as hosts read it: Gain and Mix may change on any thread.
HostStatusLine Effect::status_line(const Diagnostics& d) {
    const auto current = settings(); // Read once: a host may change them meanwhile.
    return host_status(d.filter, d.host, d.log_written, current, bypass_.load(),
                       true, // Choose Filter in the window.
                       // Uninitialized, the Latency setting the next
                       // initialization uses, as VST3's status() (AU-19).
                       d.running ? latency_.load() : current.latency);
}

HostReportFacts Effect::report_facts(const Diagnostics& d) {
    HostReportFacts facts;
    facts.format = core_.tag();
    facts.host = d.host;
    facts.max_frames = d.max_frames;
    facts.running = d.running;
    facts.settings = settings();
    facts.latency_frames = d.running ? latency_.load() : facts.settings.latency;
    const auto tail = tail_.load();
    facts.tail_frames = tail.frames;
    facts.tail_rate = tail.rate;
    facts.log_written = d.log_written;
    facts.bypassed = bypass_.load();
    facts.chooses_files = true; // Choose Filter in the window (load_property).
    facts.turned_down_db = core_.turned_down_db();
#if defined(CONVOLVER_AU_READER_LIBSNDFILE)
    facts.file_reader = sndfile_version();
#else
    facts.file_reader = "macOS AudioToolbox";
#endif
    return facts;
}

std::uint64_t Effect::publish(const Diagnostics& d, HostReport* report) {
    const auto facts = report_facts(d);
    std::uint64_t count = 0;
    {
        // Not the control lock: the snapshot's readers do not wait for a load.
        std::lock_guard counting(report_count_lock_);
        count = report_count_(d.filter, facts);
    }
    if (report)
        *report = host_report(d.filter, facts);
    return count;
}

void Effect::notify_status(bool wait) noexcept {
    if (const auto hook = status_notifying_for_tests)
        hook(GetComponentInstance());
    // The status was worked out before its lines were logged: if writing
    // them changed whether the log can be written, say so now. Unless
    // `wait`, the lock is only tried (AU-23): the window's reads and the
    // bypass come here just after a lock they only tried, so as not to wait
    // for a load, and a load may have taken it since. While another call
    // holds it, the Latency work, which may wait, updates the status
    // (request_status()).
    if (diagnostics()->log_written != host_log_written()) {
        if (wait) {
            const Locked lock(*this);
            if (diagnostics()->log_written != host_log_written())
                update_status();
        } else {
            const HostInstance::TryLocked lock(core_);
            if (!lock.owns())
                request_status();
            else if (diagnostics()->log_written != host_log_written())
                update_status();
        }
    }
    tell_parameter(status_parameter);
    // AU-6: Convolver's window rereads the report. On the main thread (AU-17).
    tell_listeners(notice_report);
}

bool Effect::confirm_rendered() noexcept {
    if (!core_.settling.playing() || !core_.filter.awaiting())
        return false;
    update_status(); // Confirms it.
    return true;
}

std::shared_ptr<const Effect::Diagnostics> Effect::report_locked(bool& faults, bool& confirmed) {
    // As for the Status text: faults Render signalled are explained here,
    // and a chosen filter the host renders is confirmed (PLUG-27). Only an
    // update that has observed new faults rewrites the Status value,
    // which Render may have just set to Fault. A Fault Render wrote that is
    // not explained yet is taken in at once; faults that go on after it at
    // most every ten seconds (HostInstance::faults_due()), so an open window does not log a
    // line twice a second (the independent review).
    const bool unexplained = host_status_value(core_.filter, known_layout().has_value(),
                                               bypass_.load()) != HostStatus::fault &&
                             Globals()->GetParameter(status_parameter) ==
                                 static_cast<AudioUnitParameterValue>(HostStatus::fault);
    if (core_.faults_due(!unexplained))
        faults = observe_faults();
    confirmed = confirm_rendered();
    if (faults && !confirmed)
        update_status();
    return diagnostics();
}

HostReport Effect::report() {
    HostReport r;
    poll(&r);
    return r;
}

std::uint64_t Effect::report_count() {
    return poll(nullptr);
}

std::uint64_t Effect::poll(HostReport* report) {
    bool faults = false, confirmed = false;
    std::uint64_t count = 0;
    {
        // A load or the Latency work holds the lock while it prepares a
        // filter, which can take a while: the window then gets the report of
        // the snapshot at once, which describes what plays until that call
        // finishes (PLUG-39 step 4a), and rereads when the call notifies
        // (AU-6). Faults Render counted since are explained at the next read
        // that gets the lock.
        const HostInstance::TryLocked lock(core_);
        if (!lock.owns())
            return publish(*diagnostics(), report);
        count = publish(*report_locked(faults, confirmed), report);
    }
    if (faults) // As when a host reads the Status text.
        core_.write_log();
    if (faults || confirmed)
        notify_status();
    return count;
}

std::optional<HostMeters> Effect::meters(bool& busy) {
    // As poll(): a load or the Latency work may hold the lock for a while.
    const HostInstance::TryLocked lock(core_);
    busy = !lock.owns();
    return busy ? std::nullopt : core_.meters();
}

bool Effect::reset_meters() {
    const HostInstance::TryLocked lock(core_);
    if (!lock.owns())
        return false;
    core_.reset_meters();
    return true;
}

bool Effect::edit_outputs(const OutputEdit& edit) {
    OutputEdited done;
    std::uint32_t slot = 0;
    {
        const Locked lock(*this);
        slot = shown_slot();
        done = core_.edit_outputs(edit);
        update_status(); // The report's snapshot, and a Bypass that is silent now.
    }
    core_.write_log();
    notify_status();
    // As load_file() tells the host; GarageBand heeds only the present preset,
    // which stays the one it is.
    if (done.project) {
        slots_changed(slot);
        tell_listeners(notice_class_info | notice_present_preset);
    }
    return done.refused.empty();
}

bool Effect::edit_comparison(const ComparisonEdit& edit) {
    HostInstance::Compared done;
    bool latency = false;
    std::uint32_t slot = 0;
    {
        const Locked lock(*this);
        slot = shown_slot();
        observe_faults(); // As install().
        // EDGE-13: a filter with another delay to report plays in a processor of
        // its own.
        done = core_.edit_comparison(
            edit, settings(), bypass_.load(), layout_,
            {.max_frames = GetMaxFramesPerSlice(),
             .bypassed = bypass_.load(),
             .host_bypass = true,
             .prepare = latency_preparation_for_tests},
            [this, &latency](std::unique_ptr<HostProcessor> built,
                             const HostInstance::Installed& accepted) noexcept {
                if (const auto& applied = accepted.change.settings)
                    store(*applied);
                core_.playing.offer(std::move(built));
                latency = publish_timing();
            });
        if (done.installed)
            if (const auto& applied = done.installed->change.settings) {
                if (!done.installed->restarted) // Restarted: stored before the offer.
                    store(*applied);
                note_applied(*applied); // Logged with the edit.
            }
        latency = publish_timing() || latency;
        update_status();
    }
    tell_listeners(latency ? notice_tail | notice_latency : notice_tail);
    core_.write_log();
    notify_status();
    if (done.installed) {
        if (done.installed->change.settings)
            settings_changed();
        slots_changed(slot);
        tell_listeners(notice_class_info | notice_present_preset); // As edit_outputs().
    }
    return done.refused.empty();
}

std::optional<ResponseAnalysis::Answer> Effect::response() {
    // As meters(): a load or the Latency work may hold the lock for a while.
    const HostInstance::TryLocked lock(core_);
    if (!lock.owns())
        return std::nullopt;
    return core_.response();
}

OSStatus Effect::GetParameterList(AudioUnitScope scope, AudioUnitParameterID* list, UInt32& count) {
    if (scope != kAudioUnitScope_Global)
        return AUBase::GetParameterList(scope, list, count);
    count = static_cast<UInt32>(parameter_order.size());
    if (list)
        std::copy(parameter_order.begin(), parameter_order.end(), list);
    return noErr;
}

OSStatus Effect::GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id,
                                  AudioUnitParameterInfo& info) {
    if (scope != kAudioUnitScope_Global)
        return kAudioUnitErr_InvalidParameter;
    constexpr auto settable = kAudioUnitParameterFlag_HasCFNameString |
                              kAudioUnitParameterFlag_IsReadable |
                              kAudioUnitParameterFlag_IsWritable;
    switch (id) {
    case status_parameter:
        FillInParameterName(info, CFSTR("Status"), false);
        info.unit = kAudioUnitParameterUnit_Indexed;
        info.minValue = 0;
        info.maxValue = static_cast<AudioUnitParameterValue>(host_status_names.size() - 1);
        info.defaultValue = static_cast<AudioUnitParameterValue>(HostStatus::no_filter);
        // Readable, not writable: hosts show it and never automate it.
        info.flags = kAudioUnitParameterFlag_HasCFNameString | kAudioUnitParameterFlag_IsReadable |
                     kAudioUnitParameterFlag_ValuesHaveStrings;
        return noErr;
    case gain_parameter:
        FillInParameterName(info, CFSTR("Gain"), false);
        info.unit = kAudioUnitParameterUnit_Decibels;
        info.minValue = static_cast<AudioUnitParameterValue>(min_gain_db);
        info.maxValue = static_cast<AudioUnitParameterValue>(max_gain_db);
        info.defaultValue = 0;
        info.flags = settable;
        return noErr;
    case gain_mode_parameter:
        // PLUG-10: a menu, not automated, as Latency.
        FillInParameterName(info, CFSTR("Gain mode"), false);
        info.unit = kAudioUnitParameterUnit_Indexed;
        info.minValue = 0;
        info.maxValue = static_cast<AudioUnitParameterValue>(gain_mode_count - 1);
        info.defaultValue = static_cast<AudioUnitParameterValue>(GainMode::set);
        info.flags = settable | kAudioUnitParameterFlag_ValuesHaveStrings |
                     kAudioUnitParameterFlag_NonRealTime;
        return noErr;
    case mix_parameter:
        FillInParameterName(info, CFSTR("Mix"), false);
        info.unit = kAudioUnitParameterUnit_Percent;
        info.minValue = 0;
        info.maxValue = 100;
        info.defaultValue = 100;
        info.flags = settable;
        return noErr;
    case latency_parameter:
        // A menu of block sizes. A change needs a new processor and leaves a
        // short gap in the sound, so hosts are asked not to automate it.
        FillInParameterName(info, CFSTR("Latency"), false);
        info.unit = kAudioUnitParameterUnit_Indexed;
        info.minValue = 0;
        info.maxValue = static_cast<AudioUnitParameterValue>(host_latencies.size() - 1);
        info.defaultValue = default_latency_index;
        info.flags = settable | kAudioUnitParameterFlag_ValuesHaveStrings |
                     kAudioUnitParameterFlag_NonRealTime;
        return noErr;
    case match_loudness_parameter:
    case report_filter_delay_parameter: {
        // Tick boxes, not automated, as Gain mode and Latency.
        const bool match = id == match_loudness_parameter;
        FillInParameterName(info, match ? CFSTR("Match loudness") : CFSTR("Report filter delay"),
                            false);
        info.unit = kAudioUnitParameterUnit_Boolean;
        info.minValue = 0;
        info.maxValue = 1;
        info.defaultValue = 0;
        info.flags = settable | kAudioUnitParameterFlag_NonRealTime;
        return noErr;
    }
    case width_parameter:
        FillInParameterName(info, CFSTR("Width"), false);
        info.unit = kAudioUnitParameterUnit_Percent;
        info.minValue = 0;
        info.maxValue = max_width_percent;
        info.defaultValue = 100;
        info.flags = settable;
        return noErr;
    case filter_slot_parameter:
        // Automated: a switch takes effect from the next render, crossfaded.
        FillInParameterName(info, CFSTR("Filter Slot"), false);
        info.unit = kAudioUnitParameterUnit_Indexed;
        info.minValue = 0;
        info.maxValue = static_cast<AudioUnitParameterValue>(max_bank_slots - 1);
        info.defaultValue = 0;
        info.flags = settable | kAudioUnitParameterFlag_ValuesHaveStrings;
        return noErr;
    default:
        return kAudioUnitErr_InvalidParameter;
    }
}

OSStatus Effect::GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id,
                                          CFArrayRef* out) {
    if (scope != kAudioUnitScope_Global ||
        (id != status_parameter && id != latency_parameter && id != gain_mode_parameter &&
         id != filter_slot_parameter))
        return kAudioUnitErr_InvalidProperty;
    if (!out) // Asked whether the strings exist.
        return noErr;
    std::vector<cf_owned<CFStringRef>> names;
    std::vector<CFTypeRef> values;
    try {
        if (id == status_parameter)
            for (const auto* name : host_status_names)
                names.push_back(cf_string(name));
        else if (id == gain_mode_parameter)
            for (std::size_t i = 0; i < gain_mode_count; ++i)
                names.push_back(cf_string(gain_mode_label(static_cast<GainMode>(i))));
        else if (id == filter_slot_parameter)
            for (std::uint32_t slot = 0; slot < max_bank_slots; ++slot)
                names.push_back(cf_string(slot_label(diagnostics()->filter, slot)));
        else
            for (const auto frames : host_latencies)
                names.push_back(cf_string(latency_value_text(frames, 0)));
        for (const auto& name : names) {
            if (!name) // Out of memory: CFArrayCreate must not be handed a null.
                return kAudioUnitErr_InvalidProperty;
            values.push_back(name.get());
        }
    } catch (...) { // Out of memory.
        return kAudioUnitErr_InvalidProperty;
    }
    *out = CFArrayCreate(nullptr, values.data(), static_cast<CFIndex>(values.size()),
                         &kCFTypeArrayCallBacks);
    return *out ? noErr : OSStatus{kAudioUnitErr_InvalidProperty};
}

void Effect::tell_parameter(AudioUnitParameterID id) noexcept {
    AudioUnitEvent event{};
    event.mEventType = kAudioUnitEvent_ParameterValueChange;
    event.mArgument.mParameter = {GetComponentInstance(), id, kAudioUnitScope_Global, 0};
    AUEventListenerNotify(nullptr, nullptr, &event);
}

void Effect::slots_changed(std::uint32_t before) noexcept {
    if (shown_slot() != before)
        tell_parameter(filter_slot_parameter);
    tell_listeners(notice_slot_names);
}

// As AUBase::SetParameter, nonblocking but not noexcept: the SDK's loose
// real-time contract lets AUBase throw, and its dispatcher catches.
AUSDK_BEGIN_NO_RT_NOEXCEPT_WARNINGS
OSStatus Effect::GetParameter(AudioUnitParameterID id, AudioUnitScope scope,
                              AudioUnitElement element,
                              AudioUnitParameterValue& value) AUSDK_RTSAFE {
    if (id != filter_slot_parameter || scope != kAudioUnitScope_Global || element != 0)
        return AUBase::GetParameter(id, scope, element, value);
    value = static_cast<AudioUnitParameterValue>(shown_slot());
    return noErr;
}

OSStatus Effect::SetParameter(AudioUnitParameterID id, AudioUnitScope scope,
                              AudioUnitElement element, AudioUnitParameterValue value,
                              UInt32 /*offset*/) AUSDK_RTSAFE {
    // ROBUST-21: the unit has parameters only in the global scope. AUBase
    // would add one to another scope's map, allocating, perhaps on the audio
    // thread.
    if (scope != kAudioUnitScope_Global || element != 0)
        return kAudioUnitErr_InvalidParameter;
    if (id == status_parameter)
        return noErr;
    if (id == filter_slot_parameter) {
        AUSDK_RT_UNSAFE_BEGIN("An atomic store, and the Latency queue's wake-up")
        if (const auto slot = slot_at(value); slot && slot != core_.shown_slot()) {
            core_.ask_slot(*slot);
            request_slot();
        }
        AUSDK_RT_UNSAFE_END
        return noErr;
    }
    if (std::ranges::find(parameter_order, id) == parameter_order.end())
        return kAudioUnitErr_InvalidParameter;
    // DIAG-40: Mix at 0% (dry only), between and 100% (wet only) each affect
    // the Status value and text, so crossing either boundary wakes the queue.
    const auto mix_band = [](AudioUnitParameterValue mix) noexcept AUSDK_RTSAFE {
        return mix <= 0 ? 0 : mix >= 100 ? 2 : 1;
    };
    const int before_mix =
        id == mix_parameter ? mix_band(Globals()->GetParameterRT(mix_parameter)) : 0;
    AUSDK_RT_UNSAFE_BEGIN("Clamping, then a store into the existing parameter map")
    store(id, value);
    AUSDK_RT_UNSAFE_END
    // Whatever thread this is (an audio thread, a render callback), the
    // unit's Latency queue applies it (request_latency()).
    if (id == latency_parameter || id == report_filter_delay_parameter)
        request_latency();
    else if (id == gain_mode_parameter || id == match_loudness_parameter)
        request_level();
    else if (id == mix_parameter &&
             before_mix != mix_band(Globals()->GetParameterRT(mix_parameter)))
        request_status();
    return noErr;
}
AUSDK_END_NO_RT_NOEXCEPT_WARNINGS

OSStatus Effect::GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope,
                                 AudioUnitElement element, UInt32& size, bool& writable) {
    // Convolver's own properties are all global.
    if (scope != kAudioUnitScope_Global)
        return AUBase::GetPropertyInfo(id, scope, element, size, writable);
    if (id == kAudioUnitProperty_BypassEffect || id == kAudioUnitProperty_OfflineRender ||
        id == reset_meters_property || id == stop_response_property) {
        size = sizeof(UInt32);
        writable = true;
        return noErr;
    }
    if (id == test_failure_property) {
        size = sizeof(TestFailure);
        writable = false;
        return noErr;
    }
    if (id == kAudioUnitProperty_ParameterStringFromValue) {
        size = sizeof(AudioUnitParameterStringFromValue);
        writable = false;
        return noErr;
    }
    if (id == report_property || id == diagnostics_property || id == report_count_property ||
        id == meters_property || id == response_state_property || id == response_property ||
        id == other_response_property) {
        size = sizeof(CFTypeRef);
        writable = false;
        return noErr;
    }
    if (id == manual_level_property) {
        size = sizeof(ManualLevel);
        writable = true;
        return noErr;
    }
    if (id == edit_outputs_property || id == edit_comparison_property) {
        size = sizeof(CFDataRef);
        writable = true;
        return noErr;
    }
    if (loads_file(id) || id == save_aligned_copy_property) {
        size = sizeof(CFStringRef);
        writable = true;
        return noErr;
    }
    if (id == kAudioUnitProperty_CocoaUI) {
        if (!view_bundle())
            return kAudioUnitErr_InvalidProperty; // Registered without the bundle (the tests).
        size = sizeof(AudioUnitCocoaViewInfo);
        writable = false;
        return noErr;
    }
    return AUBase::GetPropertyInfo(id, scope, element, size, writable);
}

OSStatus Effect::GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element,
                             void* data) {
    if (scope != kAudioUnitScope_Global)
        return AUBase::GetProperty(id, scope, element, data);
    if (id == kAudioUnitProperty_BypassEffect || id == kAudioUnitProperty_OfflineRender) {
        const bool on = id == kAudioUnitProperty_BypassEffect ? bypass_.load() : offline_.load();
        const UInt32 value = on ? 1 : 0;
        std::memcpy(data, &value, sizeof value);
        return noErr;
    }
    if (id == test_failure_property) {
        TestFailure t;
        const Locked lock(*this);
        if (const auto& f = core_.filter.failure()) {
            t.present = 1;
            t.kind = static_cast<UInt32>(f->kind);
            t.source = static_cast<UInt32>(f->request.source);
            t.silent = f->silent ? 1 : 0;
            t.request = f->request.number;
            t.sample_rate = f->sample_rate;
            t.inputs = static_cast<UInt32>(f->inputs);
            t.outputs = static_cast<UInt32>(f->outputs);
            f->message.problem.copy(t.problem, sizeof t.problem - 1);
            f->message.cause.copy(t.cause, sizeof t.cause - 1);
            f->message.fix.copy(t.fix, sizeof t.fix - 1);
            f->message.note.copy(t.note, sizeof t.note - 1);
        }
        std::memcpy(data, &t, sizeof t);
        return noErr;
    }
    if (id == save_aligned_copy_property) {
        CFTypeRef value = nullptr;
        try {
            const auto why = copy_refused();
            value = cf_string(why.problem + "\n" + why.cause + "\n" + why.fix).release();
        } catch (...) { // Out of memory.
        }
        return hand_over(value, data);
    }
    if (id == report_property || id == diagnostics_property) {
        CFTypeRef value = nullptr;
        try {
            const auto r = report();
            if (id == report_property) {
                // PLUG-39 step 5: the report encoded once (encode_report()).
                const auto bytes = encode_report(r);
                value = data_of(bytes);
            } else {
                // PLUG-10: the output meters too, or a line saying they
                // could not be read while a load held the lock.
                bool busy = false;
                const auto m = meters(busy);
                value = cf_string(diagnostics_text(r, core_.tag(), m, busy)).release();
            }
        } catch (...) { // Out of memory.
        }
        return hand_over(value, data);
    }
    if (id == meters_property) {
        CFDataRef value = nullptr;
        bool busy = false;
        try {
            const auto m = meters(busy);
            const auto bytes = m ? encode_meters(*m) : std::string();
            if (!busy)
                value = data_of(bytes);
        } catch (...) { // Out of memory.
        }
        return hand_over(value, data);
    }
    if (id == response_state_property || id == response_property || id == other_response_property) {
        CFDataRef value = nullptr;
        try {
            auto answer = response();
            std::string bytes;
            if (answer && id == response_state_property)
                bytes = encode_response_state(*answer);
            else if (answer)
                if (const auto& of = id == other_response_property
                                         ? answer->other
                                         : static_cast<ResponseAnalysis::Result&>(*answer);
                    of.response)
                    bytes = encode_response(*of.response, of.identity);
            if (!bytes.empty())
                value = data_of(bytes);
        } catch (...) { // Out of memory.
        }
        return hand_over(value, data);
    }
    if (id == report_count_property) {
        SInt64 count = 0;
        try {
            count = static_cast<SInt64>(report_count());
        } catch (...) { // Out of memory.
            return kAudioUnitErr_InvalidPropertyValue;
        }
        return hand_over(CFNumberCreate(nullptr, kCFNumberSInt64Type, &count), data);
    }
    if (id == load_property) {
        std::string path;
        try {
            const Locked lock(*this);
            if (const auto& r = core_.filter.accepted(); r.source == HostFilterSource::file)
                path = r.path;
        } catch (...) {
            return kAudioUnitErr_InvalidPropertyValue;
        }
        return hand_over(cf_string(path).release(), data);
    }
    if (id == kAudioUnitProperty_CocoaUI) {
        const auto bundle = view_bundle();
        if (!bundle)
            return kAudioUnitErr_InvalidProperty;
        // The class names carry the version, so two Convolver builds in one
        // host keep their own windows (Objective-C has one class namespace).
        cf_owned<CFURLRef> location(CFBundleCopyBundleURL(bundle));
        cf_owned<CFStringRef> name(CFStringCreateWithCString(
            nullptr, CONVOLVER_AU_VIEW_FACTORY_NAME, kCFStringEncodingUTF8));
        if (!location || !name)
            return kAudioUnitErr_InvalidProperty;
        AudioUnitCocoaViewInfo info{location.release(), {name.release()}};
        std::memcpy(data, &info, sizeof info); // The caller releases the URL and the name.
        return noErr;
    }
    if (id == kAudioUnitProperty_ParameterStringFromValue) {
        // The Status parameter's current value reads as the unit's status
        // line; any other value (or no value: the current one) as its name.
        auto* request = static_cast<AudioUnitParameterStringFromValue*>(data);
        if (request->inParamID == gain_mode_parameter) {
            const auto value =
                request->inValue ? *request->inValue : Globals()->GetParameter(gain_mode_parameter);
            try {
                request->outString = cf_string(gain_mode_label(gain_mode_at(value))).release();
            } catch (...) {
                return kAudioUnitErr_InvalidPropertyValue;
            }
            return request->outString ? noErr : OSStatus{kAudioUnitErr_InvalidPropertyValue};
        }
        if (request->inParamID == filter_slot_parameter) { // EDGE-4
            const auto slot = request->inValue ? slot_at(*request->inValue) : shown_slot();
            try {
                request->outString =
                    slot ? cf_string(slot_label(diagnostics()->filter, *slot)).release() : nullptr;
            } catch (...) {
                return kAudioUnitErr_InvalidPropertyValue;
            }
            return request->outString ? noErr : OSStatus{kAudioUnitErr_InvalidPropertyValue};
        }
        if (request->inParamID == latency_parameter) {
            // A Latency value reads as its menu name (auval asks, as for any
            // parameter whose values have strings).
            const auto value =
                request->inValue ? *request->inValue : Globals()->GetParameter(latency_parameter);
            // The host's rate once it has initialized the unit (PLUG-44).
            const int rate = IsInitialized() ? static_cast<int>(std::lround(host_rate_.load())) : 0;
            try {
                request->outString =
                    cf_string(latency_value_text(host_latencies[latency_index(value)], rate))
                        .release();
            } catch (...) {
                return kAudioUnitErr_InvalidPropertyValue;
            }
            return request->outString ? noErr : OSStatus{kAudioUnitErr_InvalidPropertyValue};
        }
        if (request->inParamID != status_parameter)
            return kAudioUnitErr_InvalidParameter;
        std::string text;
        bool faults = false, confirmed = false;
        try {
            const Locked lock(*this);
            // A host showing Fault, which Render wrote, asks for its text:
            // the faults are explained here, on the host's control thread.
            faults = observe_faults();
            confirmed = confirm_rendered(); // PLUG-27: read while it renders.
            if (faults && !confirmed)
                update_status();
            // Gain or Mix may have changed, on any thread (PLUG-10).
            const auto line = status_line(*diagnostics());
            const auto current = static_cast<AudioUnitParameterValue>(line.status);
            const auto value = request->inValue ? *request->inValue : current;
            // ROBUST-21: no value out of lround()'s range reaches it.
            const bool listed =
                std::isfinite(value) && value > -1 &&
                value < static_cast<AudioUnitParameterValue>(host_status_names.size());
            const auto index = listed ? static_cast<long>(std::lround(value)) : -1;
            if (value == current)
                text = line.text;
            else if (index >= 0 && index < static_cast<long>(host_status_names.size()))
                text = host_status_names[static_cast<std::size_t>(index)];
        } catch (...) {
            return kAudioUnitErr_InvalidPropertyValue;
        }
        if (faults)
            core_.write_log();
        if (faults || confirmed)
            notify_status();
        if (text.empty())
            return kAudioUnitErr_InvalidPropertyValue;
        request->outString =
            CFStringCreateWithCString(nullptr, text.c_str(), kCFStringEncodingUTF8);
        return request->outString ? noErr : OSStatus{kAudioUnitErr_InvalidPropertyValue};
    }
    return AUBase::GetProperty(id, scope, element, data);
}

// Bypass is stored for Render to apply with HostProcessor::set_bypass: a 1.33 ms
// ramp to the input delayed by the latency, or to silence where the filter has
// no dry signal, with the filter running on underneath. Never a reset.
OSStatus Effect::SetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element,
                             const void* data, UInt32 size) {
    if (scope != kAudioUnitScope_Global)
        return AUBase::SetProperty(id, scope, element, data, size);
    if (id == kAudioUnitProperty_BypassEffect) {
        if (!data || size < sizeof(UInt32))
            return kAudioUnitErr_InvalidPropertyValue;
        UInt32 value = 0;
        std::memcpy(&value, data, sizeof value);
        bypass_.store(value != 0);
        // PLUG-22: the Status says Bypassed. Faults Render met are explained
        // first, so the new status does not hide them. While another call
        // holds the lock (a load preparing a filter can take a while) this
        // waits for nothing. That call may already have set the status, or
        // may never set it (the Latency work with an unchanged Latency, the
        // CI failure of 2f3cb80), so the Latency work's serial queue, which
        // may wait, shows the bypass once the lock is free (AU-16; the
        // pattern is TODO PLUG-30).
        bool faults = false, updated = false;
        try {
            const HostInstance::TryLocked lock(core_);
            if (lock.owns()) {
                faults = observe_faults();
                update_status();
                updated = true;
            }
        } catch (...) { // Out of memory: the status follows at the next update.
        }
        if (!updated)
            request_status();
        if (faults)
            core_.write_log();
        if (updated)
            notify_status();
        return noErr;
    }
    if (id == kAudioUnitProperty_OfflineRender) { // EDGE-23: offline renders are not timed.
        if (!data || size < sizeof(UInt32))
            return kAudioUnitErr_InvalidPropertyValue;
        UInt32 value = 0;
        std::memcpy(&value, data, sizeof value);
        offline_.store(value != 0);
        return noErr;
    }
    if (id == reset_meters_property) {
        if (!data || size < sizeof(UInt32))
            return kAudioUnitErr_InvalidPropertyValue;
        return reset_meters() ? noErr : OSStatus{kAudioUnitErr_CannotDoInCurrentContext};
    }
    if (id == manual_level_property) {
        ManualLevel level;
        if (!data || size < sizeof level)
            return kAudioUnitErr_InvalidPropertyValue;
        std::memcpy(&level, data, sizeof level);
        choose_manual(level);
        return noErr;
    }
    if (id == stop_response_property) {
        if (!data || size < sizeof(UInt32))
            return kAudioUnitErr_InvalidPropertyValue;
        try {
            core_.stop_response();
        } catch (...) { // The analysis's own mutex failed: it finishes and is kept.
        }
        return noErr;
    }
    if (id == edit_outputs_property || id == edit_comparison_property) {
        CFDataRef bytes = nullptr;
        if (!data || size < sizeof bytes)
            return kAudioUnitErr_InvalidPropertyValue;
        std::memcpy(&bytes, data, sizeof bytes);
        if (!bytes || CFGetTypeID(bytes) != CFDataGetTypeID())
            return kAudioUnitErr_InvalidPropertyValue;
        try {
            const std::string_view given{reinterpret_cast<const char*>(CFDataGetBytePtr(bytes)),
                                         static_cast<std::size_t>(CFDataGetLength(bytes))};
            bool done = false;
            if (id == edit_comparison_property) {
                const auto edit = decode_comparison_edit(given);
                done = edit && edit_comparison(*edit);
            } else {
                const auto edit = decode_output_edit(given);
                done = edit && edit_outputs(*edit);
            }
            return done ? noErr : OSStatus{kAudioUnitErr_InvalidPropertyValue};
        } catch (...) { // Out of memory: nothing changed.
            return kAudioUnitErr_InvalidPropertyValue;
        }
    }
    if (loads_file(id) || id == save_aligned_copy_property) {
        CFStringRef path = nullptr;
        if (!data || size < sizeof path)
            return kAudioUnitErr_InvalidPropertyValue;
        std::memcpy(&path, data, sizeof path);
        if (!path || CFGetTypeID(path) != CFStringGetTypeID())
            return kAudioUnitErr_InvalidPropertyValue;
        if (id == save_aligned_copy_property) {
            try {
                return save_aligned_copy(file_path(path))
                           ? noErr
                           : OSStatus{kAudioUnitErr_InvalidPropertyValue};
            } catch (...) { // Out of memory.
                return kAudioUnitErr_InvalidPropertyValue;
            }
        }
        try {
            return load_file(file_path(path), *loads_file(id));
        } catch (...) {
            // Out of memory before the failure could be recorded (ROBUST-7);
            // an accepted file has a filter, which this leaves playing.
            fail_unrecorded();
            return kAudioUnitErr_InvalidPropertyValue;
        }
    }
    return AUBase::SetProperty(id, scope, element, data, size);
}
} // namespace convolver::au
