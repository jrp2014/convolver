// SPDX-License-Identifier: GPL-2.0-or-later
#include "chosen_file.hpp"
#include "convolver_version.hpp"
#include "host_instance.hpp"
#include "parameters.hpp"
#include "ports.hpp"
#include "sound_files.hpp"
#include "state.hpp"
#include <chrono>

namespace convolver::clap_adapter {
using Plugin = const clap_plugin_t*;
#define CLAP_NUMBER_TEXT_(n) #n
#define CLAP_NUMBER_TEXT(n) CLAP_NUMBER_TEXT_(n)
constexpr char sdk[] = "CLAP " CLAP_NUMBER_TEXT(CLAP_VERSION_MAJOR) "." CLAP_NUMBER_TEXT(
    CLAP_VERSION_MINOR) "." CLAP_NUMBER_TEXT(CLAP_VERSION_REVISION);
#undef CLAP_NUMBER_TEXT
#undef CLAP_NUMBER_TEXT_
const char* const features[] = {CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_REVERB,
                                CLAP_PLUGIN_FEATURE_STEREO,       CLAP_PLUGIN_FEATURE_SURROUND,
                                CLAP_PLUGIN_FEATURE_AMBISONIC,    nullptr};
const clap_plugin_descriptor_t descriptor{CLAP_VERSION,
                                          identity::clap_id.data(),
                                          "Convolver",
                                          identity::vendor.data(),
                                          identity::vendor_url.data(),
                                          nullptr,
                                          nullptr,
                                          CONVOLVER_VERSION_STRING,
                                          "Multichannel FIR convolution",
                                          features};

struct Instance {
    clap_plugin_t plugin{};
    const clap_host_t* host;
    const clap_host_latency_t* latency_host{};
    const clap_host_tail_t* tail_host{};
    const clap_host_params_t* params_host{};
    const clap_host_preset_load_t* preset_host{};
    const clap_host_state_t* state_host{};
    HostInstance core{identity::max_channels, "CLAP"};
    Ports ports;
    HostLayout layout{};
    Values values;
    // Activation and deactivation exclude audio calls. State and parameter
    // reads can overlap them, so share only atomics with the audio thread.
    bool active = false;
    bool pending_text = false;
    uint32_t playing_latency = 0;
    std::atomic<bool> restart{}, callback{}, offline{};
    std::atomic<uint32_t> tail{};
    uint32_t reported_tail = 0;
    double reported_status = static_cast<double>(HostStatus::no_filter);

    explicit Instance(const clap_host_t* h) : host(h) {}
    static Instance& get(Plugin p) {
        return *static_cast<Instance*>(p->plugin_data);
    }
    template <class T> void query(const char* id, const T*& extension) {
        extension = static_cast<const T*>(host->get_extension(host, id));
    }
    bool init() {
        set_host_log_sdk(sdk);
        query(CLAP_EXT_LATENCY, latency_host);
        query(CLAP_EXT_TAIL, tail_host);
        query(CLAP_EXT_PARAMS, params_host);
        query(CLAP_EXT_STATE, state_host);
        query(CLAP_EXT_PRESET_LOAD, preset_host);
        return true;
    }
    void update_status() noexcept {
        values.data[status] = static_cast<double>(host_status_value(
            core.filter, core.settling.known(layout), values.settings(), values.bypassed()));
    }
    void update_tail() noexcept {
        auto frames = published_tail(core.host(), core.filter).frames;
        tail = std::min(frames, static_cast<uint32_t>(INT32_MAX - 1) - playing_latency) +
               playing_latency;
    }
    bool activate(double rate, uint32_t min_frames, uint32_t max_frames) {
        if (active || !std::isfinite(rate) || rate <= 0 || rate > INT32_MAX || !min_frames ||
            min_frames > max_frames || max_frames > INT32_MAX)
            return false;
        const auto previous = playing_latency;
        {
            HostInstance::Locked lock(core);
            layout = ports.layout(rate);
            active = core.start(layout, max_frames, values.settings(), values.bypassed());
            if (active) {
                playing_latency = static_cast<uint32_t>(core.host()->latency_frames());
                restart = false;
                update_tail();
            } else {
                core.stop(true);
                layout = {};
            }
            update_status();
        }
        core.write_log();
        if (active && previous != playing_latency && latency_host)
            latency_host->changed(host);
        notify_text();
        return active;
    }
    void deactivate() {
        {
            HostInstance::Locked lock(core);
            core.observe_faults();
            core.stop(true);
            layout = {}; // CLAP supplies the next sample rate only in activate().
            active = false;
            restart = false;
            update_status();
        }
        core.write_log();
        notify_text(); // No restart is pending once inactive.
    }
    void request_latency() noexcept {
        if (active && values.settings().latency != playing_latency && !restart.exchange(true))
            host->request_restart(host);
    }
    void notify_text() {
        const bool pending = active && values.settings().latency != playing_latency;
        if (pending_text != pending) {
            pending_text = pending;
            if (params_host)
                params_host->rescan(host, CLAP_PARAM_RESCAN_TEXT);
        }
    }
    void refresh() {
        callback = false;
        {
            HostInstance::Locked lock(core);
            core.observe_faults();
            update_status();
        }
        core.write_log();
        notify_text();
    }
    void schedule() noexcept {
        if (!callback.exchange(true))
            host->request_callback(host);
    }
    static bool save(Plugin p, const clap_ostream_t* stream) try {
        auto& s = get(p);
        HostSnapshot snapshot;
        vst3::ControllerState name;
        {
            HostInstance::Locked lock(s.core);
            snapshot = s.core.filter.snapshot();
            snapshot.settings = s.values.settings();
            snapshot.bypass = s.values.bypassed();
            name.name = filter_file_name(s.core.filter.accepted());
            if (!name.name.empty())
                name.identity = filter_identity_text(s.core.filter.saved_identity());
        }
        save_state(stream, snapshot, name);
        return true;
    } catch (...) {
        return false;
    }

    void install(HostState state, const HostRequest& request) {
        // Use the current processor even when the saved Latency differs.
        // The host owns the restart, including when it happens.
        auto result = core.install(std::move(state), request, layout);
        values.take(result.change);
        core.log_accepted(result, layout, request.kind, values.settings(), values.bypassed());
    }
    template <class Load> bool replace(Load load) {
        bool ok = false;
        {
            HostInstance::Locked lock(core);
            try {
                ok = load();
            } catch (...) {
                ok = false;
            }
            if (!ok)
                core.refuse(values.bypassed());
            update_status();
            update_tail();
        }
        core.write_log();
        request_latency();
        notify_text();
        if (params_host)
            params_host->rescan(host, CLAP_PARAM_RESCAN_VALUES);
        return ok;
    }
    static bool restore(Plugin p, const clap_istream_t* stream) try {
        auto& s = get(p);
        // Host streams can call back into the plug-in. Read outside the lock.
        vst3::ControllerState name;
        HostState state;
        try {
            state = read_state(stream, name);
        } catch (const std::exception& e) {
            return s.replace([&] {
                s.core.filter.reject(dynamic_cast<const NewerHostState*>(&e)
                                         ? HostFailureKind::state_newer
                                         : HostFailureKind::state_unreadable,
                                     state_read_message(e));
                return false;
            });
        }
        if (!state.settings)
            state.settings.emplace();
        return s.replace([&] {
            s.install(std::move(state), {});
            if (auto id = parse_filter_identity_text(name.identity);
                id && *id == s.core.filter.saved_identity())
                s.core.filter.offer_name(std::move(name.name), *id);
            return true;
        });
    } catch (...) {
        return false;
    }
    static bool load_file(Plugin p, uint32_t kind, const char* path, const char* key) try {
        auto& s = get(p);
        // Capture the advice under the lock. A host callback after replace()
        // can start another load and change the recorded failure.
        std::string reason;
        bool ok =
            kind == CLAP_PRESET_DISCOVERY_LOCATION_FILE && path && *path && !key && s.replace([&] {
#ifdef __APPLE__
                auto& reader = detail::audio_toolbox_files();
#else
                auto& reader = detail::libsndfile_files();
#endif
                const auto check = chosen_file_check(
                    s.core.filter, s.core.settling.check(HostRequestKind::chosen_file),
                    s.core.settling.known(s.layout));
                auto chosen = read_chosen_request(path, check, reader);
                if (!chosen.state) {
                    const auto& why = chosen.failure;
                    s.core.filter.reject(why.kind, why.message, chosen.request, why.filter(),
                                         why.host);
                    if (s.preset_host)
                        reason = s.core.filter.error();
                    return false;
                }
                s.install(std::move(*chosen.state), chosen.request);
                return true;
            });
        if (ok && s.state_host)
            s.state_host->mark_dirty(s.host);
        if (s.preset_host) {
            if (ok)
                s.preset_host->loaded(s.host, kind, path, key);
            else
                s.preset_host->on_error(s.host, kind, path, key, 0,
                                        reason.empty() ? "Cannot load this filter"
                                                       : reason.c_str());
        }
        return ok;
    } catch (...) {
        return false;
    }

    template <typename Sample>
    bool render(HostProcessor& processor, Sample** in, Sample** out, uint32_t first,
                uint32_t count) noexcept {
        std::array<const Sample*, identity::max_channels> inputs{};
        std::array<Sample*, identity::max_channels> outputs{};
        for (size_t i = 0; i < layout.inputs; ++i)
            inputs[i] = in[i] ? in[i] + first : nullptr;
        for (size_t i = 0; i < layout.outputs; ++i)
            outputs[i] = out[i] ? out[i] + first : nullptr;
        auto settings = values.settings();
        processor.set_gain_db(settings.gain_db);
        processor.set_mix(settings.mix);
        processor.set_gain_mode(settings.gain_mode);
        processor.set_bypass(values.bypassed());
        return processor.process({inputs.data(), layout.inputs}, {outputs.data(), layout.outputs},
                                 count);
    }
    template <class Render>
    bool events(const clap_input_events_t* in, const clap_output_events_t* out, uint32_t frames,
                Render segment) noexcept {
        uint32_t start = 0;
        bool changed = false;
        const auto count = in ? in->size(in) : 0u;
        for (uint32_t n = 0; n < count; ++n) {
            auto* h = in->get(in, n);
            if (!h || h->space_id != CLAP_CORE_EVENT_SPACE_ID ||
                h->type != CLAP_EVENT_PARAM_VALUE || h->size < sizeof(clap_event_param_value_t))
                continue;
            auto& e = *reinterpret_cast<const clap_event_param_value_t*>(h);
            const auto i = index_of(e.param_id);
            if (i >= status || !std::isfinite(e.value) || e.note_id != -1 || e.port_index != -1 ||
                e.channel != -1 || e.key != -1)
                continue;
            const auto at = std::clamp(h->time, start, frames);
            if (at > start && !segment(start, at - start))
                return false;
            start = at;
            const auto& spec = parameters[i];
            auto v = std::clamp(e.value, spec.minimum, spec.maximum);
            if (spec.flags & CLAP_PARAM_IS_STEPPED)
                v = std::trunc(v);
            if (values.data[i].exchange(v) != v)
                changed = true;
        }
        if (start < frames && !segment(start, frames - start))
            return false;
        if (changed) {
            request_latency();
            if (active)
                schedule();
            else {
                // Inactive, flush runs on the main thread.
                update_status();
                notify_text();
            }
        }
        const auto current = values[status];
        if (out && current != reported_status) {
            clap_event_param_value_t event{{sizeof(event), 0, CLAP_CORE_EVENT_SPACE_ID,
                                            CLAP_EVENT_PARAM_VALUE, CLAP_EVENT_DONT_RECORD},
                                           parameters[status].id,
                                           nullptr,
                                           -1,
                                           -1,
                                           -1,
                                           -1,
                                           current};
            if (out->try_push(out, &event.header))
                reported_status = current;
        }
        return true;
    }
    // A call that does not match the host's own setup (a longer block than
    // activate() allowed, other channel counts, missing buffers) is a fault,
    // as VST3's refuse_block() counts it: Status shows Fault and the log says
    // why, from on_main_thread().
    clap_process_status refuse(HostProcessor& processor, bool counted = false) noexcept {
        if (!counted)
            processor.refuse_call();
        if (processor.fault_to_signal()) {
            processor.fault_signalled();
            schedule();
        }
        return CLAP_PROCESS_ERROR;
    }
    clap_process_status process(const clap_process_t& data) noexcept {
        const bool timed = !offline;
        const auto began =
            timed ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        auto held = core.playing.hold<0>();
        auto* processor = held.get();
        if (!processor) // CLAP calls process() only while active, which built one.
            return CLAP_PROCESS_ERROR;
        if (data.frames_count > processor->max_frames() || data.audio_inputs_count != 1 ||
            data.audio_outputs_count != 1 || !data.audio_inputs || !data.audio_outputs)
            return refuse(*processor);
        auto& in = data.audio_inputs[0];
        auto& out = data.audio_outputs[0];
        if (in.channel_count != layout.inputs || out.channel_count != layout.outputs)
            return refuse(*processor);
        out.constant_mask = 0;
        core.settling.played();
        bool counted = true; // HostProcessor counts the calls it refuses itself.
        auto segment = [&](uint32_t offset, uint32_t n) {
            if (in.data32 && out.data32)
                return render(*processor, in.data32, out.data32, offset, n);
            if (in.data64 && out.data64)
                return render(*processor, in.data64, out.data64, offset, n);
            counted = false; // Buffers of neither size, or of two sizes.
            return false;
        };
        if (!events(data.in_events, data.out_events, data.frames_count, segment))
            return refuse(*processor, counted);
        if (timed)
            processor->count_time(std::chrono::steady_clock::now() - began, data.frames_count);
        else
            processor->offline_call();
        if (processor->fault_to_signal()) {
            processor->fault_signalled();
            schedule();
        }
        if (auto next = tail.load(); next != reported_tail) {
            reported_tail = next;
            if (tail_host)
                tail_host->changed(host);
        }
        return CLAP_PROCESS_CONTINUE;
    }
};
Instance& instance(Plugin p) {
    return Instance::get(p);
}
const clap_plugin_params_t params{
    [](Plugin) -> uint32_t { return parameter_count; },
    info,
    [](Plugin p, clap_id id, double* value) {
        auto i = index_of(id);
        if (!value || i == parameter_count)
            return false;
        *value = instance(p).values[i];
        return true;
    },
    [](Plugin p, clap_id id, double value, char* text, uint32_t capacity) {
        auto& s = instance(p);
        if (id == parameters[status].id && s.pending_text && value == s.values[status]) {
            int n = std::snprintf(text, capacity, "%s (Latency changes on restart)",
                                  host_status_names[static_cast<size_t>(value)]);
            if (n >= 0 && static_cast<uint32_t>(n) < capacity)
                return true;
        }
        return format(p, id, value, text, capacity);
    },
    parse,
    [](Plugin p, const clap_input_events_t* in, const clap_output_events_t* out) {
        instance(p).events(in, out, 0, [](uint32_t, uint32_t) { return true; });
    }};
const clap_plugin_audio_ports_t audio_ports{
    [](Plugin, bool) { return 1u; },
    [](Plugin p, uint32_t i, bool in, clap_audio_port_info_t* out) {
        return instance(p).ports.info(in, i, out);
    }};
const clap_plugin_audio_ports_config_t configs{
    [](Plugin) -> uint32_t { return identity::fixed_layouts.size(); }, Ports::config,
    [](Plugin p, clap_id id) {
        if (instance(p).active)
            return false;
        for (const auto& l : identity::fixed_layouts)
            if (Ports::id(l) == id) {
                instance(p).ports = Ports::fixed(l);
                return true;
            }
        return false;
    }};
using Request = clap_audio_port_configuration_request_t;
const clap_plugin_configurable_audio_ports_t configurable{
    [](Plugin p, const Request* r, uint32_t n) {
        return !instance(p).active && instance(p).ports.configure(r, n, false);
    },
    [](Plugin p, const Request* r, uint32_t n) {
        return !instance(p).active && instance(p).ports.configure(r, n, true);
    }};
const clap_plugin_surround_t surround{
    [](Plugin, uint64_t m) { return supported_mask(m); },
    [](Plugin p, bool in, uint32_t index, uint8_t* map, uint32_t capacity) {
        const auto& port = instance(p).ports.get(in);
        if (index || !map || capacity < port.channels || !port.mask)
            return 0u;
        uint32_t n = 0;
        for (uint8_t i = 0; i < identity::speakers.size(); ++i)
            if (port.mask & (1u << i))
                map[n++] = i;
        return n;
    }};
const clap_plugin_ambisonic_t ambisonic{
    [](Plugin, const clap_ambisonic_config_t* c) { return supported(c); },
    [](Plugin p, bool in, uint32_t index, clap_ambisonic_config_t* out) {
        auto& port = instance(p).ports.get(in);
        if (index || !out || !is(port.type, CLAP_PORT_AMBISONIC))
            return false;
        *out = port.ambi;
        return true;
    }};
const clap_plugin_latency_t latency_ext{[](Plugin p) { return instance(p).playing_latency; }};
const clap_plugin_tail_t tail_ext{[](Plugin p) { return instance(p).tail.load(); }};
const clap_plugin_state_t state_ext{Instance::save, Instance::restore};
const clap_plugin_preset_load_t preset{Instance::load_file};
const clap_plugin_render_t render_ext{[](Plugin) { return false; },
                                      [](Plugin p, clap_plugin_render_mode m) {
                                          if (m != CLAP_RENDER_REALTIME && m != CLAP_RENDER_OFFLINE)
                                              return false;
                                          instance(p).offline = m == CLAP_RENDER_OFFLINE;
                                          return true;
                                      }};
const clap_plugin_remote_controls_t remote{
    [](Plugin) { return 1u; },
    [](Plugin, uint32_t i, clap_remote_controls_page_t* page) {
        if (i || !page)
            return false;
        *page = {};
        std::snprintf(page->page_name, sizeof(page->page_name), "Convolver");
        std::fill_n(page->param_ids, CLAP_REMOTE_CONTROLS_COUNT, CLAP_INVALID_ID);
        size_t j = 0;
        for (auto param : {gain, mix, mode, bypass})
            page->param_ids[j++] = parameters[param].id;
        return true;
    }};
const void* extension(Plugin, const char* id) {
    if (is(id, CLAP_EXT_PARAMS))
        return &params;
    if (is(id, CLAP_EXT_LATENCY))
        return &latency_ext;
    if (is(id, CLAP_EXT_TAIL))
        return &tail_ext;
    if (is(id, CLAP_EXT_AUDIO_PORTS))
        return &audio_ports;
    if (is(id, CLAP_EXT_AUDIO_PORTS_CONFIG))
        return &configs;
    if (is(id, CLAP_EXT_CONFIGURABLE_AUDIO_PORTS))
        return &configurable;
    if (is(id, CLAP_EXT_SURROUND))
        return &surround;
    if (is(id, CLAP_EXT_AMBISONIC))
        return &ambisonic;
    if (is(id, CLAP_EXT_STATE))
        return &state_ext;
    if (is(id, CLAP_EXT_PRESET_LOAD))
        return &preset;
    if (is(id, CLAP_EXT_RENDER))
        return &render_ext;
    if (is(id, CLAP_EXT_REMOTE_CONTROLS))
        return &remote;
    return nullptr;
}
Plugin create(const clap_plugin_factory_t*, const clap_host_t* host, const char* id) try {
    if (!host || !clap_version_is_compatible(host->clap_version) || !is(id, descriptor.id))
        return nullptr;
    auto* s = new Instance(host);
    s->plugin = {&descriptor,
                 s,
                 [](Plugin p) { return instance(p).init(); },
                 [](Plugin p) { delete &instance(p); },
                 [](Plugin p, double rate, uint32_t lo, uint32_t hi) {
                     return instance(p).activate(rate, lo, hi);
                 },
                 [](Plugin p) { instance(p).deactivate(); },
                 [](Plugin p) { return instance(p).active; },
                 [](Plugin) {},
                 [](Plugin p) {
                     auto held = instance(p).core.playing.hold<0>();
                     if (auto* h = held.get())
                         h->reset();
                 },
                 [](Plugin p, const clap_process_t* d) -> clap_process_status {
                     return d ? instance(p).process(*d) : CLAP_PROCESS_ERROR;
                 },
                 extension,
                 [](Plugin p) { instance(p).refresh(); }};
    return &s->plugin;
} catch (...) {
    return nullptr;
}
const clap_plugin_factory_t factory{
    [](const clap_plugin_factory_t*) { return 1u; },
    [](const clap_plugin_factory_t*, uint32_t i) { return i ? nullptr : &descriptor; }, create};
} // namespace convolver::clap_adapter

// No mutable DSO resources. Repeated matched entry init/deinit pairs are harmless.
extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry{
    CLAP_VERSION, [](const char*) { return true; }, [] {},
    [](const char* id) -> const void* {
        using namespace convolver::clap_adapter;
        return is(id, CLAP_PLUGIN_FACTORY_ID) ? &factory : nullptr;
    }};

#ifdef CONVOLVER_CLAP_TEST
// Only the linked lifecycle driver sees the contract's private failure record.
namespace convolver::clap_adapter {
std::optional<HostFailure> failure_for_test(Plugin p) {
    auto& core = instance(p).core;
    HostInstance::Locked lock(core);
    return core.filter.failure();
}
} // namespace convolver::clap_adapter
#endif
