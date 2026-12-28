// SPDX-License-Identifier: GPL-2.0-or-later
// The Audio Unit's saved state and filter loading: preset checks, the saved
// settings, SaveState and RestoreState, a file chosen in the window, and
// installing a new filter or recording its refusal (see effect.cpp).
#include "advice.hpp"
#include "aligned_copy.hpp"
#include "chosen_file.hpp"
#include "core_foundation.hpp"
#include "effect.hpp"
#include "file_pair.hpp"
#include "filter_set.hpp"
#include "host_log.hpp"
#include "presets.hpp"
#include "utf8.hpp"
#include <AudioToolbox/AudioUnitUtilities.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <exception>
#include <new>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace convolver::au {
namespace {
// AU-7: the global parameter values in AUBase's saved "data" blob, read with
// bounds checks (AUBase's own reader has none): for each scope and element,
// big-endian scope, element and count, then count pairs of ID and value bits.
// Nothing when the blob is malformed.
std::optional<std::vector<std::pair<AudioUnitParameterID, AudioUnitParameterValue>>>
saved_parameters(CFDataRef data) {
    std::vector<std::pair<AudioUnitParameterID, AudioUnitParameterValue>> found;
    const auto* p = CFDataGetBytePtr(data);
    const auto size = static_cast<std::size_t>(CFDataGetLength(data));
    std::size_t at = 0;
    const auto word = [&](UInt32& out) {
        if (size - at < 4)
            return false;
        out = (UInt32{p[at]} << 24) | (UInt32{p[at + 1]} << 16) | (UInt32{p[at + 2]} << 8) |
              UInt32{p[at + 3]};
        at += 4;
        return true;
    };
    while (at < size) {
        UInt32 scope = 0, element = 0, count = 0;
        if (!word(scope) || !word(element) || !word(count) || count > (size - at) / 8)
            return std::nullopt;
        for (UInt32 i = 0; i < count; ++i) {
            UInt32 id = 0, bits = 0;
            word(id);
            word(bits);
            if (scope == kAudioUnitScope_Global && element == 0)
                found.emplace_back(id, std::bit_cast<AudioUnitParameterValue>(bits));
        }
    }
    return found;
}

// The Latency menu before PERF-2 put 0 frames first: state saved by those
// versions holds a position in this list (see latency_frames_key). Its
// default, 256 frames, reopens at the new default, 0, as VST3 projects saved
// at the default do (jrp, 8 November 2026): the AU saves its Latency even at
// the default, so a deliberate 256 reopens at 0 too.
constexpr std::array<std::size_t, 7> earlier_latencies{64, 128, 256, 512, 1024, 2048, 4096};
constexpr std::size_t earlier_default = 256;

CFStringRef latency_key() {
    static const CFStringRef key = cf_string(latency_frames_key).release();
    return key;
}

// PERF-2: the saved Latency as a position in this version's menu. State
// saved since 0 frames led the menu says the frames under latency_key();
// older state says only its position in earlier_latencies, which is mapped
// to the same frames, except the earlier default. A Latency that is not in the menu is left out, so
// the unit keeps its Latency.
void current_latency_position(
    CFDictionaryRef dict,
    std::vector<std::pair<AudioUnitParameterID, AudioUnitParameterValue>>& saved) {
    const auto at =
        std::ranges::find_if(saved, [](const auto& p) { return p.first == latency_parameter; });
    if (at == saved.end())
        return;
    std::optional<std::size_t> frames;
    if (const auto value = CFDictionaryGetValue(dict, latency_key())) {
        SInt64 n = -1;
        if (CFGetTypeID(value) == CFNumberGetTypeID() &&
            CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberSInt64Type, &n) && n >= 0)
            frames = static_cast<std::size_t>(n);
    } else if (!std::isnan(at->second)) {
        const auto last = static_cast<AudioUnitParameterValue>(earlier_latencies.size() - 1);
        frames = earlier_latencies[static_cast<std::size_t>(
            std::clamp<AudioUnitParameterValue>(std::round(at->second), 0, last))];
        if (*frames == earlier_default)
            frames = default_host_latency;
    }
    const auto found = frames ? std::ranges::find(host_latencies, *frames) : host_latencies.end();
    if (found == host_latencies.end()) {
        saved.erase(at);
        return;
    }
    at->second = static_cast<AudioUnitParameterValue>(found - host_latencies.begin());
}

CFStringRef state_key() {
    static const CFStringRef key = cf_string(presets::au_state_key).release();
    return key;
}
// PLUG-53: the filter file's name, beside the standard preset name.
CFStringRef filter_name_key() {
    static const CFStringRef key = cf_string(presets::au_filter_name_key).release();
    return key;
}

// The checks AUBase::RestoreState makes, before anything changes: Apple's
// preset version and this component's subtype and manufacturer.
Advice foreign(CFDictionaryRef dict, const AudioComponentDescription& desc) {
    const auto number = [&](CFStringRef key, SInt32& out) {
        const auto value = CFDictionaryGetValue(dict, key);
        return value && CFGetTypeID(value) == CFNumberGetTypeID() &&
               CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberSInt32Type, &out);
    };
    SInt32 version = -1, subtype = 0, manufacturer = 0;
    constexpr auto fix = "Choose a preset saved from Convolver, or make one from a .vstpreset "
                         "with convolver-preset.";
    if (CFDictionaryContainsKey(dict, CFSTR(kAUPresetPartKey)))
        return {.problem =
                    "the preset is for one part of a multi-part instrument, not a whole effect",
                .cause = "Only a preset saved for a whole effect can hold a Convolver filter.",
                .fix = fix};
    if (!number(CFSTR(kAUPresetVersionKey), version) || version != 0)
        return {.problem = "it is not an Audio Unit preset in the form Convolver reads",
                .cause = "Every Audio Unit preset says which form it takes, and this one names "
                         "another form or none, so it may be damaged or made by another program.",
                .fix = fix};
    if (!number(CFSTR(kAUPresetSubtypeKey), subtype) ||
        !number(CFSTR(kAUPresetManufacturerKey), manufacturer) ||
        static_cast<UInt32>(subtype) != desc.componentSubType ||
        static_cast<UInt32>(manufacturer) != desc.componentManufacturer)
        return {.problem = "the preset belongs to another plug-in",
                .cause = "An Audio Unit preset names the plug-in that saved it, and this one "
                         "names another plug-in, or none.",
                .fix = fix};
    return {};
}
} // namespace

OSStatus Effect::SaveState(CFPropertyListRef* out) {
    if (!out)
        return kAudioUnitErr_InvalidPropertyValue;
    // DIAG-1: hosts may not say that saving failed, so the log does.
    const auto failed = [this](OSStatus status, const char* why) noexcept {
        this->log([&] {
            return std::string(save_failure_message) + " " + why + " (Audio Unit status " +
                   std::to_string(status) + ").";
        });
        return status;
    };
    cf_owned<CFMutableDataRef> data;
    std::string filter_name;
    bool faults = false;
    try {
        HostSnapshot state;
        {
            const Locked lock(*this);
            // Hosts save often (autosave too): faults are explained here as well.
            faults = observe_faults();
            if (faults)
                update_status();
            // PERF-26: the filter shared, not copied; the preset's own name
            // (PLUG-53) and the filter file's from the same moment.
            state = core_.filter.snapshot(settings(), layout_.inputs);
            if (state.configuration || state.list || state.bank)
                filter_name = filter_file_name(core_.filter.accepted());
            if (host())
                host()->collect();
        }
        // PERF-26 (jrp's review of 7bd024f): encoded outside the lock.
        if (const auto hook = saving_for_tests)
            hook();
        // Bypass stays out of ClassInfo: in Audio Units the host owns
        // kAudioUnitProperty_BypassEffect and restores it itself (owner's
        // decision, 23 October 2026: follow each format's convention).
        // PERF-53: encoded straight into the CFData the host receives, so
        // the filter is not also held in a vector that CFDataCreate copies.
        const auto view = state.view();
        const auto size = encoded_host_state_size(view);
        if (size > max_host_state_bytes)
            throw std::length_error("host state exceeds limit");
        data.reset(CFDataCreateMutable(nullptr, static_cast<CFIndex>(size)));
        if (!data)
            throw std::bad_alloc();
        CFDataSetLength(data.get(), static_cast<CFIndex>(size));
        encode_host_state(
            view,
            std::span(reinterpret_cast<std::byte*>(CFDataGetMutableBytePtr(data.get())), size));
    } catch (const std::exception& e) {
        return failed(kAudioUnitErr_InvalidPropertyValue, e.what());
    } catch (...) {
        return failed(kAudioUnitErr_InvalidPropertyValue, "Cannot encode the filter");
    }
    if (faults) {
        core_.write_log();
        notify_status();
    }
    // AU-7: AUBase writes the parameter values (Gain, Mix and Latency, and
    // Status, which RestoreState ignores) under "data".
    if (const auto result = AUBase::SaveState(out); result != noErr)
        return failed(result, "Cannot save the Audio Unit parameters");
    // AUBase::SaveState creates a mutable dictionary.
    auto* dict = static_cast<CFMutableDictionaryRef>(const_cast<void*>(*out));
    CFDictionarySetValue(dict, state_key(), data.get());
    // PERF-2: the Latency in frames too (latency_frames_key).
    const auto frames = static_cast<SInt64>(settings().latency);
    const cf_owned<CFNumberRef> latency(CFNumberCreate(nullptr, kCFNumberSInt64Type, &frames));
    if (!latency) {
        CFRelease(*out);
        *out = nullptr;
        return failed(kAudioUnitErr_InvalidPropertyValue, "Cannot save Latency");
    }
    CFDictionarySetValue(dict, latency_key(), latency.get());
    // PLUG-53: the filter file's name, which the window shows while the
    // preset name (AUBase's "name") heads it. Left out when unknown, or
    // when memory runs out: the window then names the filter by the
    // preset name alone, as before.
    if (!filter_name.empty() && filter_name.size() <= max_filter_name_bytes)
        if (const auto name = cf_string(filter_name))
            CFDictionarySetValue(dict, filter_name_key(), name.get());
    return noErr;
}

// An empty instance that fails its first load plays silence, not identity,
// without allocating: memory may have run out (ROBUST-3), maybe before the
// failure could be recorded (ROBUST-7).
bool Effect::silence_failed_first_load() noexcept {
    core_.filter.fail_request(host());
    return publish_timing();
}

void Effect::fail_unrecorded() noexcept {
    try {
        bool latency = false;
        {
            const Locked lock(*this);
            latency = silence_failed_first_load();
            update_status();
        }
        if (latency)
            tell_listeners(notice_latency);
        notify_status();
    } catch (...) { // The lock could not be taken.
    }
}

void Effect::reject(HostFailureKind kind, const Advice& why, const HostRequest& request,
                    const Configuration* carried, const std::optional<HostLayout>& host) {
    bool latency = false;
    {
        const Locked lock(*this);
        observe_faults(); // Explained under the filter that played.
        core_.filter.reject(kind, why, request, carried, host);
        // ROBUST-14: the line under the same lock as the rejection, so a load
        // or restore on another thread cannot change the failure it explains.
        core_.refuse(bypass_.load());
        latency = publish_timing();
        update_status();
    }
    if (latency)
        tell_listeners(notice_latency);
    core_.write_log();
    notify_status();
}

// RestoreState's and a chosen file's common step: `next` through
// HostFilter::load as `request`, then the log lines and notifications.
// `saved`: the settings from a restored state, applied if it is accepted.
bool Effect::install(HostState next, const HostRequest& request, const SavedSettings* saved,
                     bool settings_unreadable) {
    bool accepted = false, latency = false, settings_set = false;
    // PLUG-119, for a file chosen in the window.
    const HostInstance::LoudFile loud{
        [this] { return settings(); },
        [this] {
            store(gain_mode_parameter, static_cast<AudioUnitParameterValue>(GainMode::estimate));
        },
        bypass_.load()};
    {
        const Locked lock(*this);
        if (const auto hook = load_started_for_tests)
            hook();
        observe_faults(); // Explained under the filter that played; a load clears them.
        // A bypass flag in the state (from another format's preset) is
        // ignored: the host owns bypass, as SaveState explains. Restored
        // parameters are settings like a chosen preset's. Restored state's settings are its
        // parameters only: any its Convolver state carries (from a VST3 preset) are ignored, as
        // they always were. A chosen preset brings its own in `next`.
        if (request.kind != HostRequestKind::chosen_file)
            next.settings = saved ? saved_settings(*saved) : std::nullopt;
        // Initialized, a prepared replacement is published to the audio
        // thread; uninitialized, the next initialization installs the filter.
        // PLUG-38: state holding the filter that plays keeps it and its
        // history; the restored settings ramp to theirs.
        const auto now = layout_;
        std::optional<HostInstance::Installed> installed;
        try {
            // PERF-72: settings that bring another Latency while a processor
            // plays are played by a processor built for it, so the filter is
            // prepared once and the Latency queue finds nothing to change.
            // The restored parameters are stored first, so Render plays them
            // from that processor's first slice (jrp's review of PR 696).
            installed.emplace(core_.install(
                std::move(next), request, now,
                {.max_frames = GetMaxFramesPerSlice(),
                 .bypassed = bypass_.load(),
                 .host_bypass = true,
                 .prepare = latency_preparation_for_tests},
                [this, &latency](std::unique_ptr<HostProcessor> built,
                                 const HostInstance::Installed& accepted) noexcept {
                    if (const auto& applied = accepted.change.settings)
                        store(*applied);
                    core_.playing.offer(std::move(built));
                    // GetLatency() gives the new latency at once
                    // (jrp's audit, 17 December 2026).
                    latency = publish_timing();
                    if (const auto hook = offered_for_tests)
                        hook();
                },
                loud));
        } catch (...) {
            core_.refuse(bypass_.load()); // Why this request failed.
        }
        accepted = installed.has_value();
        if (accepted) {
            if (const auto& applied = installed->change.settings) {
                if (!installed->restarted) // Restarted: stored before the offer.
                    store(*applied);
                // The restored mode is in place: the "Restored settings"
                // below say so, not the Latency queue.
                applied_gain_mode_ = applied->gain_mode;
            }
        }
        if (accepted && installed->too_loud_db) {
            applied_gain_mode_ = GainMode::estimate; // Logged with the file.
            settings_set = true;
        }
        // EDGE-20: Gain, in Manual.
        settings_set = settings_set || (accepted && core_.filter.accepted().aligned);
        // ROBUST-21: after the restored settings, so that uninitialized the
        // restored Latency is what the host reads at once.
        latency = publish_timing() || latency; // Either here or at the offer.
        if (accepted) {
            // PLUG-62: as every format says it, with the saved failure it
            // restored, not an older failure found at initialization. Hosts
            // such as GarageBand restore a project after starting the unit,
            // so the settings restored are listed.
            core_.log_accepted(*installed, now, request.kind, settings(), bypass_.load());
        }
        update_status();
    }
    // Listeners may call back into the unit, so notify outside the lock; on
    // the main thread, as a restore may run on another (AU-17).
    tell_listeners(latency ? notice_tail | notice_latency : notice_tail);
    if (settings_set)
        settings_changed();
    if (accepted && settings_unreadable)
        core_.lines.add("The preset's parameter values (its \"data\" entry) could not be read, so "
                        "Gain, Gain mode, Mix and Latency keep their values.");
    core_.write_log();
    notify_status();
    return accepted;
}

namespace {
// macOS's reader, not libsndfile, so the component needs nothing beyond
// macOS (jrp's decision, 30 October 2026); CONVOLVER_AU_FILE_READER=LIBSNDFILE
// builds the fallback.
const detail::SoundFiles& sound_files() {
#if defined(CONVOLVER_AU_READER_LIBSNDFILE)
    return detail::libsndfile_files();
#else
    return detail::audio_toolbox_files();
#endif
}
} // namespace

bool Effect::save_aligned_copy(const std::string& path) {
    const auto host = [this] {
        const Locked lock(*this);
        return known_layout();
    }();
    auto refused = convolver::save_aligned_copy(core_, host, path, sound_files());
    const Locked lock(*this);
    copy_refused_ = std::move(refused);
    return copy_refused_.empty();
}
Advice Effect::copy_refused() {
    const Locked lock(*this);
    return copy_refused_;
}

// AU-6: a filter file chosen in Convolver's window, read with the step
// convolver-preset uses (PLUG-9) for the unit's rate and channels while it
// renders, so a list chooses its entry as in the CLI. The state then saved holds the filter
// itself, not the path, as a preset does. PLUG-26: or a Convolver .vstpreset,
// read as convolver-preset reads it (read_chosen_file()); the Gain, Mix and
// Latency it holds apply with its filter, as a preset from the host's menu
// brings them, and one without them (from convolver-preset) leaves them. The file is read before
// the control lock is taken; preparing the filter runs under it, on the host's thread that set the
// property, as a state restore does.
OSStatus Effect::load_file(const std::string& path, FileLoad how) {
    // PLUG-27: a file that does not suit the unit's formats is refused only
    // while the host renders audio through it; otherwise a single filter is
    // read as it is and kept until an initialization checks it, and a list
    // chooses its entry for the formats last rendered with, or waits for
    // them (read_filter_file()), as in VST3. PLUG-42: settled, with nothing
    // suiting playing, a single filter that does not suit is kept as a
    // preset would be, not refused. PLUG-71: read as VST3 reads it.
    // EDGE-19: or the filter after or before the one that plays in its folder.
    const bool step = how == FileLoad::next || how == FileLoad::previous;
    StepStart from;
    ChosenFileCheck check;
    {
        const Locked lock(*this);
        if (step) {
            from = step_start(core_.filter, path);
            if (!from.allowed)
                return kAudioUnitErr_InvalidPropertyValue; // As the window's buttons say.
        }
        check = chosen_file_check(core_.filter, core_.settling.check(HostRequestKind::chosen_file),
                                  known_layout());
        if (how == FileLoad::beside && !core_.filter.filter())
            how = FileLoad::chosen; // As HostFilter::load() has it.
    }
    // PLUG-53: a chosen .vstpreset's filter file name, shown beside the
    // preset's own name (HostState::preset_name).
    auto chosen = step ? read_step(from, how == FileLoad::next, check, sound_files())
                       : read_chosen_request(path, check, sound_files());
    auto& request = chosen.request;
    request.loaded_as(how);
    const bool beside = request.beside;
    const std::string chosen_path = request.path;
    auto& next = chosen.state;
    const auto& why = chosen.failure;
    std::string preset_name;
    bool accepted = false;
    if (!next && step && why.message.empty()) {
        // No other filter to step to: the window says so, and nothing changed.
        {
            const Locked lock(*this);
            core_.filter.stepped(std::move(request));
            update_status();
        }
        notify_status();
        return kAudioUnitErr_InvalidPropertyValue;
    }
    if (!next) {
        reject(why.kind, why.message, request, why.filter(), why.host);
    } else {
        preset_name = next->preset_name;
        // PLUG-26: a preset's Gain, Mix and Latency apply with its filter, but
        // not with one to compare (EDGE-4).
        const bool has_settings = next->settings.has_value() && !beside;
        accepted = install(std::move(*next), request, nullptr, false);
        if (accepted && has_settings) {
            request_latency(); // Plays at once, as a restored Latency does.
            settings_changed();
        }
    }
    // The state the host saves has changed either way (a refusal is recorded
    // in it, and an empty instance then plays silence): hosts that listen for
    // ClassInfo changes, as for a preset chosen in the plug-in, can mark the
    // project as changed.
    std::uintptr_t notices = notice_class_info;
    // GarageBand 10.4.14 ignored that (jrp's run of d1dc0a2: no save prompt,
    // and the chosen filter was lost on reopening). An accepted file also
    // becomes the present preset, a user preset (number -1) named after the
    // file, as choosing a preset would; GarageBand then asks to save (jrp's
    // run of bf7adb6). PLUG-22: the name keeps its extension, which says
    // what kind of filter it is, and the project saves it, so the window
    // names the filter after reopening (RestoreState). PLUG-53: a chosen
    // .vstpreset is named by its own name instead, as a preset from the
    // host's menu is; SaveState keeps the filter file's name beside it.
    // EDGE-4: one that came beside it leaves the name as it is.
    if (accepted && beside) {
        notices |= notice_present_preset;
    } else if (accepted) {
        const auto name = preset_name.empty() ? detail::chosen_name(chosen_path) : preset_name;
        if (const auto present = cf_string(name.empty() ? chosen_path : name)) {
            static_cast<void>(NewCustomPresetSet(AUPreset{-1, present.get()}));
            notices |= notice_present_preset;
        }
    }
    // AU-21: told through tell_listeners(), on the main thread, as the
    // unit's other notices are (AU-17): the host may set the window's
    // property on another thread, and AUBase's listener list is not safe
    // to walk there.
    tell_listeners(notices);
    return accepted ? noErr : OSStatus{kAudioUnitErr_InvalidPropertyValue};
}

OSStatus Effect::RestoreState(CFPropertyListRef plist) {
    HostState next;
    std::optional<SavedSettings> saved;
    bool settings_unreadable = false;
    try {
        if (!read_state(plist, next, saved, settings_unreadable))
            return kAudioUnitErr_InvalidPropertyValue;
    } catch (...) { // Out of memory for the failure's message (ROBUST-7).
        fail_unrecorded();
        return kAudioUnitErr_InvalidPropertyValue;
    }
    // PLUG-22: the window names the filter by the preset name saved with it,
    // which a file chosen in the window sets to the file's name (load_file).
    // AUBase's default name ("Untitled") names nothing. PLUG-53: the
    // preset's own name heads the window from the state (preset_name); the
    // filter file's name is the one saved beside it (au_filter_name_key).
    // Without that, a state with no preset name of its own (saved before
    // PLUG-53, or never named) names its filter by the preset name. VST3-31
    // (jrp's first-pass review of 0.18.27 to 0.18.34): a state with its own
    // name was saved by a version that keeps the filter file's name beside
    // it whenever it knows one, so without it there is none; the preset
    // name is then a name the host gave the preset (a user preset saved
    // under another name), not the filter file's.
    HostRequest request;
    try {
        const auto dict = static_cast<CFDictionaryRef>(plist);
        request.name = utf8_text(CFDictionaryGetValue(dict, filter_name_key()));
        if (request.name.empty() && next.preset_name.empty() && !next.bank) {
            request.name = utf8_text(CFDictionaryGetValue(dict, CFSTR(kAUPresetNameKey)));
            if (request.name == "Untitled")
                request.name.clear();
        }
        if (request.name.size() > max_filter_name_bytes)
            request.name.clear();
    } catch (...) { // Out of memory: the window says the filter came from saved state.
        request.name.clear();
    }
    const bool accepted =
        install(std::move(next), request, saved ? &*saved : nullptr, settings_unreadable);
    if (!accepted)
        return kAudioUnitErr_InvalidPropertyValue;
    // A restored Latency plays at once. GarageBand starts the unit before it
    // restores a project, so waiting for the next start would leave it unused
    // (the independent review).
    request_latency();
    if (saved)
        settings_changed();
    // The preset name and element names, as AUBase restores them. Its "data"
    // (parameter values) is left out: the settings were read above with bounds
    // checks, and AUBase reads that blob without them.
    const auto dict = static_cast<CFDictionaryRef>(plist);
    const cf_owned<CFMutableDictionaryRef> copy(CFDictionaryCreateMutableCopy(nullptr, 0, dict));
    if (!copy)
        return noErr;
    CFDictionaryRemoveValue(copy.get(), CFSTR(kAUPresetDataKey));
    static_cast<void>(AUBase::RestoreState(copy.get()));
    return noErr;
}

void Effect::settings_changed() noexcept {
    AudioUnitEvent event{};
    event.mEventType = kAudioUnitEvent_ParameterValueChange;
    for (const auto id : parameter_order) {
        event.mArgument.mParameter = {GetComponentInstance(), id, kAudioUnitScope_Global, 0};
        AUEventListenerNotify(nullptr, nullptr, &event);
    }
}

bool Effect::read_state(CFPropertyListRef plist, HostState& next,
                        std::optional<SavedSettings>& saved, bool& settings_unreadable) {
    if (!plist || CFGetTypeID(plist) != CFDictionaryGetTypeID()) {
        reject(HostFailureKind::state_unreadable,
               {.problem = "the saved project or preset is not an Audio Unit preset dictionary",
                .fix = "Load the filter again, then save the project or preset."});
        return false;
    }
    const auto dict = static_cast<CFDictionaryRef>(plist);
    try {
        if (auto why = foreign(dict, GetComponentDescription()); !why.empty())
            throw detail::AdvisedError<std::invalid_argument>(std::move(why));
        const auto value = CFDictionaryGetValue(dict, state_key());
        if (!value || CFGetTypeID(value) != CFDataGetTypeID())
            throw detail::AdvisedError<std::invalid_argument>(
                {.problem = "the preset holds no Convolver filter",
                 .cause = "It names Convolver but has no filter in it: it may be damaged or made "
                          "by another program.",
                 .fix = "Choose a preset saved from Convolver, or save one from Convolver in the "
                        "host."});
        const auto data = static_cast<CFDataRef>(value);
        const auto size = static_cast<std::size_t>(CFDataGetLength(data));
        next = decode_host_state(
            std::span(reinterpret_cast<const std::byte*>(CFDataGetBytePtr(data)), size));
    } catch (const NewerHostState& e) {
        reject(HostFailureKind::state_newer, state_read_message(e));
        return false;
    } catch (const std::exception& e) {
        reject(HostFailureKind::state_unreadable, state_read_message(e));
        return false;
    }

    // AU-7: the settings as saved with the state, applied if the state is
    // accepted. A preset from convolver-preset has none, and settings it does
    // not hold keep their values.
    if (const auto data = CFDictionaryGetValue(dict, CFSTR(kAUPresetDataKey));
        data && CFGetTypeID(data) == CFDataGetTypeID()) {
        try {
            saved = saved_parameters(static_cast<CFDataRef>(data));
            if (saved)
                current_latency_position(dict, *saved);
            // PLUG-10: state saved before the Gain mode existed played the
            // Gain setting, so it restores Set.
            if (saved && !saved->empty() && std::ranges::none_of(*saved, [](const auto& p) {
                    return p.first == gain_mode_parameter;
                }))
                saved->emplace_back(gain_mode_parameter, 0.f);
        } catch (...) { // Out of memory: the settings are left as they are.
        }
        settings_unreadable = !saved;
    }
    return true;
}
} // namespace convolver::au
