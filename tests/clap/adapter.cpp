// SPDX-License-Identifier: GPL-2.0-or-later
#include "host.hpp"
#include <iostream>

namespace convolver::clap_test {
void setting_text(Host& h) {
    h.create_unconfigured();
    auto read = h.ext<clap_plugin_params_t>(CLAP_EXT_PARAMS).text_to_value;
    double v{};
    const auto gain = identity::vst3_gain_parameter_id, mix = identity::vst3_mix_parameter_id;
    check(read(h.p, gain, "-6.25 dB", &v) && v == -6.25 && read(h.p, mix, "33.5 %", &v) &&
              v == 33.5 && read(h.p, gain, "-1e-2", &v) && v == -0.01,
          "read Gain and Mix");
    for (auto bad : {"", " 1", "1 ", "1,5", "1 %", "1 dB!", "NaN", "1e999"})
        check(!read(h.p, gain, bad, &v), "reject malformed Gain");
    check(!read(h.p, mix, "101", &v) && !read(h.p, mix, "2 dB", &v), "reject invalid Mix");
}
// Whether Status's text says a Latency change waits for the host's restart.
bool pending_latency_text(Host& h) {
    auto& params = h.ext<clap_plugin_params_t>(CLAP_EXT_PARAMS);
    char text[128]{};
    double value{};
    auto id = identity::vst3_status_parameter_id;
    check(params.get_value(h.p, id, &value) &&
              params.value_to_text(h.p, id, value, text, sizeof(text)),
          "status text");
    double parsed{};
    check(params.text_to_value(h.p, id, text, &parsed) && parsed == value, "status round trip");
    return std::string_view(text).find("restart") != std::string_view::npos;
}
// The pending text belongs to an active plug-in: deactivation, and a Latency
// chosen or cancelled while inactive, which the next activation applies,
// leave no restart to wait for.
void inactive_latency(Host& h) {
    h.create({48000, 2, 2, 512});
    check(h.activate(), "activate for inactive latency");
    h.flush(identity::vst3_latency_parameter_id, 4);
    check(pending_latency_text(h) && h.restarts == 1, "pending latency before deactivation");
    h.deactivate();
    check(!pending_latency_text(h), "deactivation clears pending latency");
    h.flush(identity::vst3_latency_parameter_id, 0);
    check(!pending_latency_text(h) && !h.snapshot().settings->latency,
          "cancel latency while inactive");
    h.flush(identity::vst3_latency_parameter_id, 4);
    check(!pending_latency_text(h) && h.restarts == 1, "choose latency while inactive");
    check(h.activate() && h.latency_frames() == 512 && !pending_latency_text(h),
          "activation applies the inactive choice");
    h.deactivate();
}
void restart_and_streams(Host& h) {
    h.create({48000, 2, 2, 512});
    check(h.activate(), "activate");
    h.flush(identity::vst3_latency_parameter_id, 3);
    h.flush(identity::vst3_latency_parameter_id, 4);
    check(h.restarts == 1 && !h.notifications && !h.latency_frames(),
          "coalesce latency until restart");
    auto pending = [&] { return pending_latency_text(h); };
    check(pending(), "show pending latency");
    h.flush(identity::vst3_latency_parameter_id, 0);
    check(!pending() && h.restarts == 1 && !h.snapshot().settings->latency,
          "cancel pending latency");
    h.flush(identity::vst3_latency_parameter_id, 4);
    check(pending() && h.restarts == 1, "reuse outstanding restart");
    auto data = h.save(1);
    check(h.snapshot().settings->latency == 512, "save pending latency");
    check(h.restore(data, 1) && h.restarts == 1, "active restore");
    std::array<double, 512> left{}, right{};
    double* channels[] = {left.data(), right.data()};
    clap_audio_buffer_t buffer{nullptr, channels, 2, 0, 0};
    clap_process_t block{};
    block.frames_count = 512;
    block.audio_inputs = &buffer;
    block.audio_outputs = &buffer;
    block.audio_inputs_count = block.audio_outputs_count = 1;
    left[0] = 1;
    auto render = [&] {
        test::audio_guard::Scope audio;
        check(h.p->process(h.p, &block) == CLAP_PROCESS_CONTINUE, "double process");
    };
    render();
    check(left[0] == 1, "old latency while restart pending");
    h.restart();
    check(!pending(), "clear pending latency");
    check(h.notifications == 1 && h.inside_change == 512 && h.latency_frames() == 512,
          "latency during activate");
    block.steady_time = 512;
    render();
    check(left[0] == 0, "new delay");
    block.steady_time += 512;
    render();
    check(left[0] == 1, "delayed impulse");
    check(h.tails == 1, "tail change");
    h.reset();
    h.deactivate();
    check(h.restore(data, 1) && h.save(3) == data, "short stream round trip");
    Writer stalled;
    stalled.limit = 0;
    check(!h.ext<clap_plugin_state_t>(CLAP_EXT_STATE).save(h.p, &stalled.stream), "stalled write");
    data.resize(5);
    check(!h.restore(data), "truncated state");
}
void status_events(Host& h) {
    h.create({48000, 2, 2, 512});
    check(h.activate(), "activate for status");
    check(!h.restore({}), "reject empty stream");
    struct Queue {
        unsigned attempts{};
        clap_event_param_value_t last{};
        clap_output_events_t events{
            this, [](const clap_output_events_t* list, const clap_event_header_t* e) {
                auto& q = *static_cast<Queue*>(list->ctx);
                ++q.attempts;
                if (e->space_id == CLAP_CORE_EVENT_SPACE_ID && e->type == CLAP_EVENT_PARAM_VALUE &&
                    e->size == sizeof(q.last))
                    q.last = *reinterpret_cast<const clap_event_param_value_t*>(e);
                return q.attempts > 1;
            }};
    } output;
    auto& params = h.ext<clap_plugin_params_t>(CLAP_EXT_PARAMS);
    // Try to overwrite the read-only status while the host refuses the first notification.
    Event input(identity::vst3_status_parameter_id, 0);
    for (int i = 0; i < 3; ++i) {
        test::audio_guard::Scope audio;
        params.flush(h.p, &input.input, &output.events);
    }
    check(output.attempts == 2 && output.last.param_id == identity::vst3_status_parameter_id &&
              output.last.value == static_cast<double>(HostStatus::load_failed) &&
              (output.last.header.flags & CLAP_EVENT_DONT_RECORD),
          "retry refused status once and do not record");
    h.deactivate();
}
void ports(Host& h) {
    h.create_unconfigured();
    const auto& cfg = h.ext<clap_plugin_audio_ports_config_t>(CLAP_EXT_AUDIO_PORTS_CONFIG);
    check(cfg.count(h.p) == identity::fixed_layouts.size(), "registry");
    for (uint32_t i = 0; i < cfg.count(h.p); ++i) {
        clap_audio_ports_config_t c{};
        check(cfg.get(h.p, i, &c) && cfg.select(h.p, c.id), "select fixed layout");
    }
    h.configure({48000, 2, 2, 512});
    const auto& push =
        h.ext<clap_plugin_configurable_audio_ports_t>(CLAP_EXT_CONFIGURABLE_AUDIO_PORTS);
    uint8_t map[] = {CLAP_SURROUND_FR, CLAP_SURROUND_FL};
    clap_audio_port_configuration_request_t r[] = {{true, 0, 1, CLAP_PORT_MONO, nullptr},
                                                   {false, 0, 2, CLAP_PORT_SURROUND, map}};
    check(!push.can_apply_configuration(h.p, r, 2) && !push.apply_configuration(h.p, r, 2),
          "reject reversed map");
    clap_audio_port_info_t in{};
    const auto& audio = h.ext<clap_plugin_audio_ports_t>(CLAP_EXT_AUDIO_PORTS);
    check(audio.get(h.p, 0, true, &in) && in.channel_count == 2, "batch rollback");
    std::swap(map[0], map[1]);
    check(push.apply_configuration(h.p, r, 2), "valid surround");
    check(audio.get(h.p, 0, true, &in) && in.in_place_pair == CLAP_INVALID_ID, "unequal counts");
    r[1].channel_count = 1;
    r[1].port_details = map;
    check(push.apply_configuration(h.p, r, 2) && audio.get(h.p, 0, true, &in) &&
              in.in_place_pair == CLAP_INVALID_ID,
          "different port types");
}
void file(Host& h, const char* path) {
    h.create_unconfigured();
    const auto& preset = h.ext<clap_plugin_preset_load_t>(CLAP_EXT_PRESET_LOAD);
    check(preset.from_location(h.p, CLAP_PRESET_DISCOVERY_LOCATION_FILE, path, nullptr),
          "IR import");
    check(h.loaded == 1 && h.preset_error.empty(), "report successful preset load");
    auto data = h.save(7);
    check(h.saved().has_value(), "filter saved");
    auto missing = std::string(path) + ".missing.wav";
    check(
        !preset.from_location(h.p, CLAP_PRESET_DISCOVERY_LOCATION_FILE, missing.c_str(), nullptr) &&
            h.loaded == 1 && h.preset_error.find("missing.wav") != std::string::npos &&
            h.preset_error.find("Fix:") != std::string::npos,
        "missing file needs its name and remedy");
    check(!preset.from_location(h.p, CLAP_PRESET_DISCOVERY_LOCATION_FILE, path, "unsupported") &&
              h.preset_error == "Cannot load this filter",
          "no stale advice for unsupported location");
    h.create_unconfigured();
    check(h.restore(data, 5) && h.save() == data, "filter and filename round trip");

    const auto required = 4 + detail::read_le32(data);
    check(data.size() > required + 4, "named filter has a CVCS suffix");
    const auto bytes = std::span<const std::byte>(data);
    h.create_unconfigured();
    check(h.restore(bytes.first(required), 1) && h.saved(), "restore without a name");
    const auto unnamed = h.save();
    check(unnamed != data, "fixture must have a saved name");
    h.create_unconfigured();
    Reader interrupted{bytes.first(required + 2), 1, true};
    auto load = h.ext<clap_plugin_state_t>(CLAP_EXT_STATE).load;
    check(load(h.p, &interrupted.stream) && h.save() == unnamed, "read error inside CVCS");
    Reader damaged{bytes.first(required - 1), 1, true};
    check(!load(h.p, &damaged.stream), "read error inside CNVS");
    data[required] ^= std::byte{1};
    h.create_unconfigured();
    check(h.restore(data) && h.save() == unnamed, "bad CVCS magic");
}
// A block longer than activate() allowed is a fault the Status shows, as in
// VST3, not a silent error.
void refused_block(Host& h, const char* path) {
    h.create({48000, 2, 2, 512});
    const auto& preset = h.ext<clap_plugin_preset_load_t>(CLAP_EXT_PRESET_LOAD);
    check(preset.from_location(h.p, CLAP_PRESET_DISCOVERY_LOCATION_FILE, path, nullptr),
          "filter for the refused block");
    check(h.activate(), "activate for the refused block");
    std::array<float, 513> left{}, right{};
    float* channels[] = {left.data(), right.data()};
    clap_audio_buffer_t buffer{channels, nullptr, 2, 0, 0};
    clap_process_t block{};
    block.frames_count = 513;
    block.audio_inputs = &buffer;
    block.audio_outputs = &buffer;
    block.audio_inputs_count = block.audio_outputs_count = 1;
    {
        test::audio_guard::Scope audio;
        check(h.p->process(h.p, &block) == CLAP_PROCESS_ERROR, "refuse an oversized block");
    }
    check(h.callback_requested(), "a refused block asks for the main thread");
    h.pump();
    double value{};
    check(h.ext<clap_plugin_params_t>(CLAP_EXT_PARAMS)
                  .get_value(h.p, identity::vst3_status_parameter_id, &value) &&
              value == static_cast<double>(HostStatus::fault),
          "a refused block shows Fault");
    h.deactivate();
}
} // namespace convolver::clap_test
int main(int argc, char** argv) try {
    using namespace convolver::clap_test;
    if (argc != 3)
        return 2;
    Module module(argv[1]);
    check(module.entry->init(argv[1]), "second init");
    module.entry->deinit();
    Host h(*module.entry);
    setting_text(h);
    restart_and_streams(h);
    inactive_latency(h);
    status_events(h);
    ports(h);
    file(h, argv[2]);
    refused_block(h, argv[2]);
    auto counts = test::audio_guard::take();
    check(!counts.allocations && !counts.locks, "audio allocation or lock");
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
