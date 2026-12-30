// SPDX-License-Identifier: GPL-2.0-or-later
// LV2 adapter tests through lilv, beyond the shared PLUG-2 cases:
// - the bundle: every PLUG-4 layout, port numbers and properties as plugin.hpp says;
// - instantiation: urid:map required, whole sample rates only;
// - status port, log messages and saved state after good and bad loads;
// - presets written by convolver-preset, and lilv's own state round trip;
// - run() calls longer than bufsz:maxBlockLength (or without it);
// - seeded lifecycle sequences checked against a small model after every step;
// - LV2-2: filter files through the worker (every way a host runs it, failures,
//   rapid loads, the preparation window with paused work, teardown), and state
//   with a path (state:mapPath, PipeWire's bare value, lilv's state files).
#include "../native/cases.hpp"
#include "../native/oracle.hpp"
#include "convolver/host.hpp"
#include "convolver/io.hpp"
#include "convolver_identities.hpp"
#include "host.hpp"
#include "host_log.hpp"
#include "plugin.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <future>
#include <iostream>
#include <limits>
#include <lv2/atom/atom.h>
#include <lv2/core/lv2.h>
#include <lv2/log/log.h>
#include <lv2/patch/patch.h>
#include <lv2/port-groups/port-groups.h>
#include <lv2/port-props/port-props.h>
#include <lv2/presets/presets.h>
#include <lv2/resize-port/resize-port.h>
#include <lv2/worker/worker.h>
#include <span>
#include <stdexcept>
#include <thread>
#include <tuple>

using namespace convolver;
namespace host = convolver::lv2_test;
namespace fs = std::filesystem;

namespace {
int failures = 0;
void check(bool condition, const std::string& what) {
    if (!condition) {
        ++failures;
        std::cout << "FAIL  " << what << '\n';
    }
}
constexpr std::size_t latency = default_host_latency;

// PLUG-21: waits for a step that must finish once nothing holds it back. A
// deadlock cannot be unwound (a thread is stuck), so the test stops at once,
// naming the step; the watchdog is generous and is not a timing check.
void finish_within(std::future<void>&& step, const std::string& what) {
    if (step.wait_for(std::chrono::seconds(60)) != std::future_status::ready) {
        std::cout << "FAIL  " << what << " did not finish within 60 s (deadlock)" << std::endl;
        std::_Exit(1);
    }
    step.get();
}

std::vector<float> read_audio(const fs::path& path) {
    AudioReader reader(path);
    std::vector<float> result, chunk(4096 * reader.info().channels);
    while (const auto frames = reader.read(chunk))
        result.insert(result.end(), chunk.begin(),
                      chunk.begin() + static_cast<std::ptrdiff_t>(frames * reader.info().channels));
    return result;
}

struct Fixture {
    std::string name;
    fs::path source;
    Configuration filter;
    std::vector<float> input; // Interleaved.
};

Configuration wrong_rate(Configuration c) {
    c.sample_rate = c.sample_rate == 44100 ? 48000 : 44100;
    return c;
}
// More inputs than the plug-in takes: refused whatever the instance's rate
// and ports, where a filter that only does not suit them is kept (PLUG-84).
Configuration too_wide(Configuration c) {
    // One beyond the largest fixed LV2 layout.
    c.input_channels = static_cast<std::size_t>(identity::max_fixed_channels) + 1;
    if (!c.input_delays.empty())
        c.input_delays.resize(c.input_channels, 0);
    return c;
}
std::vector<std::byte> state_of(const std::optional<Configuration>& c) {
    HostState s;
    s.configuration = c;
    return encode_host_state(s);
}
bool same(const std::optional<Configuration>& a, const std::optional<Configuration>& b) {
    if (!a || !b)
        return !a && !b;
    return state_of(a) == state_of(b);
}

// Plays interleaved input (silence past its end) in callbacks of `block`
// frames and returns interleaved output.
std::vector<float> render(host::Plugin& p, const std::vector<float>& input, std::size_t frames,
                          std::size_t block) {
    const auto ni = p.inputs(), no = p.outputs();
    std::vector<std::vector<float>> in(ni, std::vector<float>(block)),
        out(no, std::vector<float>(block));
    std::vector<const float*> ip(ni);
    std::vector<float*> op(no);
    std::vector<float> result(frames * no);
    for (std::size_t done = 0; done < frames;) {
        const auto n = std::min(block, frames - done);
        for (std::size_t c = 0; c < ni; ++c) {
            for (std::size_t t = 0; t < n; ++t) {
                const auto i = (done + t) * ni + c;
                in[c][t] = i < input.size() ? input[i] : 0.f;
            }
            ip[c] = in[c].data();
        }
        for (std::size_t c = 0; c < no; ++c) {
            std::fill(out[c].begin(), out[c].end(), .75f);
            op[c] = out[c].data();
        }
        p.run(ip, op, static_cast<std::uint32_t>(n));
        for (std::size_t c = 0; c < no; ++c)
            for (std::size_t t = 0; t < n; ++t)
                result[(done + t) * no + c] = out[c][t];
        done += n;
    }
    return result;
}

double worst = 0;
// Output against the double-precision oracle, within 1e-5 (PLUG-2's tolerance).
bool matches(const std::vector<float>& actual, const std::vector<double>& expected) {
    for (std::size_t i = 0; i < actual.size(); ++i) {
        const double e = i < expected.size() ? expected[i] : 0;
        const double error = std::abs(actual[i] - e);
        if (!(error <= 1e-5))
            return false;
        worst = std::max(worst, error);
    }
    return true;
}
bool silent(const std::vector<float>& v) {
    return std::all_of(v.begin(), v.end(), [](float x) { return x == 0; });
}

std::unique_ptr<host::Plugin> instance(host::World& world, const Configuration& c,
                                       const host::Features& f = {}) {
    auto p = std::make_unique<host::Plugin>(
        world, world.plugin(c.input_channels, c.output_channels), c.sample_rate, f);
    if (!p->instantiated())
        throw std::runtime_error("instantiation failed");
    return p;
}
LV2_URID chunk(host::World& world) {
    return world.urids().map(LV2_ATOM__Chunk);
}

// --- The bundle -------------------------------------------------------------------
void bundle(host::World& world) {
    auto* w = world.get();
    const auto node = [&](const char* uri) { return lilv_new_uri(w, uri); };
    LilvNode* enabled = node(LV2_CORE__enabled);
    LilvNode* latency_designation = node(LV2_CORE__latency);
    LilvNode* reports = node(LV2_CORE__reportsLatency);
    LilvNode* audio = node(LV2_CORE__AudioPort);
    LilvNode* control = node(LV2_CORE__ControlPort);
    LilvNode* input = node(LV2_CORE__InputPort);
    LilvNode* output = node(LV2_CORE__OutputPort);
    LilvNode* optional = node(LV2_CORE__connectionOptional);
    LilvNode* toggled = node(LV2_CORE__toggled);
    LilvNode* not_automatic = node(LV2_PORT_PROPS__notAutomatic);
    LilvNode* state_interface = node(LV2_STATE__interface);
    LilvNode* worker_interface = node(LV2_WORKER__interface);
    LilvNode* atom_port = node(LV2_ATOM__AtomPort);
    LilvNode* patch_message = node(LV2_PATCH__Message);
    LilvNode* patch_writable = node(LV2_PATCH__writable);
    LilvNode* minimum_size = node(LV2_RESIZE_PORT__minimumSize);
    LilvNode* filter = node(host::filter_uri().c_str());
    LilvNode* type = node("http://www.w3.org/1999/02/22-rdf-syntax-ns#type");
    LilvNode* symbol_node = node(LV2_CORE__symbol);
    LilvNode* designation = node(LV2_CORE__designation);
    LilvNode* group_node = node(LV2_PORT_GROUPS__group);
    LilvNode* main_input = node(LV2_PORT_GROUPS__mainInput);
    LilvNode* main_output = node(LV2_PORT_GROUPS__mainOutput);
    LilvNode* source = node(LV2_PORT_GROUPS__source);
    LilvNode* input_group = node(LV2_PORT_GROUPS__InputGroup);
    LilvNode* output_group = node(LV2_PORT_GROUPS__OutputGroup);
    for (const auto& layout : identity::fixed_layouts) {
        const auto uri = std::string(identity::lv2_base_uri) + std::string(layout.id);
        const auto* p = world.plugin(uri);
        check(p != nullptr, uri + ": in the bundle");
        if (!p)
            continue;
        check(lilv_plugin_verify(p), uri + ": lilv_plugin_verify");
        const auto ni = static_cast<std::uint32_t>(layout.inputs);
        const auto no = static_cast<std::uint32_t>(layout.outputs);
        check(lilv_plugin_get_num_ports(p) == lv2::port_count(ni, no), uri + ": port count");
        const auto port = [&](std::uint32_t i) { return lilv_plugin_get_port_by_index(p, i); };
        const auto symbol = [&](std::uint32_t i) {
            return std::string(lilv_node_as_string(lilv_port_get_symbol(p, port(i))));
        };
        // TEST-42: Jalv lists a plug-in's control ports, then its properties, of
        // which Filter is the only one, and takes a port's index as its place in
        // that list. The default of a control input whose index is Filter's place
        // is stored as Filter's value, and unless it is 0 Jalv crashes when a
        // filter is chosen. A control output there (output_peak in stereo) is let
        // through: Jalv 1.8.0 and 1.10.0 do not read those with JACK
        // (docs/develop/plugin-testing.md#jalv-headless).
        std::uint32_t controls = 0;
        for (std::uint32_t i = 0; i < lv2::port_count(ni, no); ++i)
            controls += lilv_port_is_a(p, port(i), control);
        if (const auto* clash = port(controls);
            clash && lilv_port_is_a(p, clash, control) && lilv_port_is_a(p, clash, input)) {
            LilvNode* value = nullptr;
            lilv_port_get_range(p, clash, &value, nullptr, nullptr);
            check(!value || lilv_node_as_float(value) == 0,
                  uri + ": Jalv would store the default of " + symbol(controls) + ", port " +
                      std::to_string(controls) +
                      ", as the Filter path, and crash when a filter is chosen: put the new "
                      "ports in another order, or give that one the default 0");
            lilv_node_free(value);
        }
        check(symbol(lv2::enabled_port) == "enabled" &&
                  lilv_port_is_a(p, port(lv2::enabled_port), control) &&
                  lilv_port_is_a(p, port(lv2::enabled_port), input),
              uri + ": enabled is control input " + std::to_string(lv2::enabled_port));
        check(lilv_plugin_get_port_by_designation(p, input, enabled) == port(lv2::enabled_port),
              uri + ": enabled has lv2:designation lv2:enabled");
        check(symbol(lv2::latency_port) == "latency" &&
                  lilv_port_is_a(p, port(lv2::latency_port), output) &&
                  lilv_port_has_property(p, port(lv2::latency_port), reports),
              uri + ": latency is a reportsLatency output");
        check(lilv_plugin_get_port_by_designation(p, output, latency_designation) ==
                  port(lv2::latency_port),
              uri + ": latency has lv2:designation lv2:latency");
        check(lilv_plugin_has_latency(p) &&
                  lilv_plugin_get_latency_port_index(p) == lv2::latency_port,
              uri + ": lilv finds the latency port");
        check(symbol(lv2::status_port) == "status" &&
                  lilv_port_is_a(p, port(lv2::status_port), output),
              uri + ": status is a control output");
        LilvScalePoints* points = lilv_port_get_scale_points(p, port(lv2::status_port));
        check(points && lilv_scale_points_size(points) == 6, uri + ": six status labels");
        const std::pair<lv2::Status, std::string> labels[] = {
            {lv2::Status::running, "Active"},          {lv2::Status::no_filter, "No filter"},
            {lv2::Status::load_failed, "Load failed"}, {lv2::Status::loading, "Loading"},
            {lv2::Status::fault, "Audio fault"},       {lv2::Status::mismatch, "Mismatch"}};
        for (const auto& [value, label] : labels) {
            bool found = false;
            LILV_FOREACH(scale_points, i, points) {
                const auto* point = lilv_scale_points_get(points, i);
                found = found || (lilv_node_as_float(lilv_scale_point_get_value(point)) ==
                                      static_cast<float>(value) &&
                                  lilv_node_as_string(lilv_scale_point_get_label(point)) == label);
            }
            check(found,
                  uri + ": status " + std::to_string(static_cast<int>(value)) + " is " + label);
        }
        lilv_scale_points_free(points);
        for (std::uint32_t c = 0; c < ni + no; ++c) {
            const auto i = lv2::first_audio_port + c;
            const bool is_input = c < ni;
            const auto expected =
                (is_input ? "in_" : "out_") + std::to_string(is_input ? c + 1 : c - ni + 1);
            check(symbol(i) == expected && lilv_port_is_a(p, port(i), audio) &&
                      lilv_port_is_a(p, port(i), is_input ? input : output),
                  uri + ": port " + std::to_string(i) + " is audio " + expected);
        }
        // LV2-16: the inputs and the outputs are each a port group, as the
        // port-groups extension defines them: the plug-in's main input and
        // main output, the output's source the input. One discrete channel
        // is mono (centre), two stereo (left, right), any other count a
        // discrete group whose channels have no designation; an Ambisonic
        // side is its order's full-sphere group, in ACN order.
        {
            LilvNodes* main_in = lilv_plugin_get_value(p, main_input);
            LilvNodes* main_out = lilv_plugin_get_value(p, main_output);
            const auto only = [](const LilvNodes* nodes) -> const LilvNode* {
                return nodes && lilv_nodes_size(nodes) == 1
                           ? lilv_nodes_get(nodes, lilv_nodes_begin(nodes))
                           : nullptr;
            };
            const auto* in_group = only(main_in);
            const auto* out_group = only(main_out);
            check(in_group && out_group && !lilv_node_equals(in_group, out_group),
                  uri + ": one main input group and one main output group");
            if (in_group && out_group) {
                check(lilv_world_ask(w, out_group, source, in_group),
                      uri + ": the output group's source is the input group");
                for (const auto& [group, count, first, side, symbol_text] :
                     {std::tuple{in_group, ni, lv2::first_audio_port, input_group, "in"},
                      std::tuple{out_group, no, lv2::first_audio_port + ni, output_group, "out"}}) {
                    const bool ambisonic = layout.input == identity::Meaning::ambisonic;
                    const auto order = std::to_string(count == 4 ? 1 : count == 9 ? 2 : 3);
                    const std::string ambisonic_group = std::string(LV2_PORT_GROUPS_PREFIX) +
                                                        "AmbisonicBH" + order + "P" + order +
                                                        "Group";
                    LilvNode* kind = node(ambisonic    ? ambisonic_group.c_str()
                                          : count == 1 ? LV2_PORT_GROUPS__MonoGroup
                                          : count == 2 ? LV2_PORT_GROUPS__StereoGroup
                                                       : LV2_PORT_GROUPS__DiscreteGroup);
                    check((!ambisonic || count == 4 || count == 9 || count == 16) &&
                              lilv_world_ask(w, group, type, side) &&
                              lilv_world_ask(w, group, type, kind),
                          uri + ": the " + symbol_text + " group's classes");
                    lilv_node_free(kind);
                    LilvNode* group_symbol = lilv_world_get(w, group, symbol_node, nullptr);
                    check(group_symbol &&
                              std::string(lilv_node_as_string(group_symbol)) == symbol_text,
                          uri + ": the " + symbol_text + " group's symbol");
                    lilv_node_free(group_symbol);
                    for (std::uint32_t c = 0; c < count; ++c) {
                        // Ambisonics: ACN 0 to N-1; mono: centre; stereo: left,
                        // right; any other discrete count: none.
                        const std::string expected_role =
                            ambisonic
                                ? std::string(LV2_PORT_GROUPS_PREFIX) + "ACN" + std::to_string(c)
                            : count == 1 ? std::string(LV2_PORT_GROUPS__center)
                            : count == 2 ? std::string(c == 0 ? LV2_PORT_GROUPS__left
                                                              : LV2_PORT_GROUPS__right)
                                         : std::string();
                        LilvNode* in = lilv_port_get(p, port(first + c), group_node);
                        LilvNode* role = lilv_port_get(p, port(first + c), designation);
                        check(in && lilv_node_equals(in, group) &&
                                  (expected_role.empty()
                                       ? role == nullptr
                                       : role && lilv_node_is_uri(role) &&
                                             lilv_node_as_uri(role) == expected_role),
                              uri + ": " + symbol(first + c) + "'s group and designation");
                        lilv_node_free(in);
                        lilv_node_free(role);
                    }
                }
            }
            lilv_nodes_free(main_in);
            lilv_nodes_free(main_out);
        }
        for (const auto& [index, name, is_input] :
             {std::tuple{lv2::control_port(ni, no), "control", true},
              std::tuple{lv2::notify_port(ni, no), "notify", false}}) {
            check(symbol(index) == name && lilv_port_is_a(p, port(index), atom_port) &&
                      lilv_port_is_a(p, port(index), is_input ? input : output) &&
                      lilv_port_supports_event(p, port(index), patch_message),
                  uri + ": " + name + " is an atom port for patch messages");
            LilvNodes* sizes = lilv_port_get_value(p, port(index), minimum_size);
            check(sizes && lilv_nodes_size(sizes) == 1 &&
                      lilv_node_as_int(lilv_nodes_get(sizes, lilv_nodes_begin(sizes))) ==
                          static_cast<int>(lv2::atom_buffer_bytes),
                  uri + ": " + name + " asks for " + std::to_string(lv2::atom_buffer_bytes) +
                      " bytes");
            lilv_nodes_free(sizes);
        }
        // LV2-7: the settings, after the atom ports, with PLUG-10's ranges and
        // defaults; the latency port reaches the largest Latency.
        const auto range = [&](std::uint32_t i) {
            LilvNode *def = nullptr, *min = nullptr, *max = nullptr;
            lilv_port_get_range(p, port(i), &def, &min, &max);
            const auto value = [](LilvNode* n) {
                return n ? static_cast<double>(lilv_node_as_float(n)) : std::nan("");
            };
            const std::array<double, 3> r{value(def), value(min), value(max)};
            for (auto* n : {def, min, max})
                lilv_node_free(n);
            return r;
        };
        check(range(lv2::latency_port)[2] == static_cast<double>(host_latencies.back()),
              uri + ": the latency port reaches " + std::to_string(host_latencies.back()));
        for (const auto& [index, name, expected] :
             {std::tuple{lv2::gain_port(ni, no), "gain",
                         std::array<double, 3>{0, min_gain_db, max_gain_db}},
              std::tuple{lv2::mix_port(ni, no), "mix", std::array<double, 3>{100, 0, 100}},
              std::tuple{lv2::latency_frames_port(ni, no), "latency_frames",
                         std::array<double, 3>{static_cast<double>(default_host_latency),
                                               static_cast<double>(host_latencies.front()),
                                               static_cast<double>(host_latencies.back())}},
              std::tuple{lv2::gain_mode_port(ni, no), "gain_mode",
                         std::array<double, 3>{0, 0, gain_mode_count - 1.0}}}) {
            check(symbol(index) == name && lilv_port_is_a(p, port(index), control) &&
                      lilv_port_is_a(p, port(index), input) && range(index) == expected,
                  uri + ": " + name + " is control input " + std::to_string(index) +
                      " with PLUG-10's range and default");
        }
        // PLUG-10: the meters, control outputs after the settings; optional,
        // as ports added under an existing URI must be.
        for (const auto& [index, name, low, high] :
             {std::tuple{lv2::output_peak_port(ni, no), "output_peak",
                         static_cast<double>(lv2::meter_floor_db),
                         static_cast<double>(lv2::meter_ceiling_db)},
              std::tuple{lv2::overs_port(ni, no), "overs", 0.0,
                         static_cast<double>(lv2::most_overs)}}) {
            const auto r = range(index);
            check(symbol(index) == name && lilv_port_is_a(p, port(index), control) &&
                      lilv_port_is_a(p, port(index), output) && r[1] == low && r[2] == high &&
                      lilv_port_has_property(p, port(index), optional),
                  uri + ": " + name + " is optional control output " + std::to_string(index) +
                      " with its range");
        }
        { // EDGE-4: optional, as a port added under an existing URI must be.
            const auto index = lv2::filter_slot_port(ni, no);
            LilvScalePoints* slots = lilv_port_get_scale_points(p, port(index));
            check(symbol(index) == "filter_slot" && lilv_port_is_a(p, port(index), control) &&
                      lilv_port_is_a(p, port(index), input) &&
                      range(index) == std::array<double, 3>{0, 0, max_bank_slots} &&
                      lilv_port_has_property(p, port(index), optional) && slots &&
                      lilv_scale_points_size(slots) == max_bank_slots + 1,
                  uri + ": filter_slot is optional control input " + std::to_string(index) +
                      " with nine choices");
            lilv_scale_points_free(slots);
        }
        // EDGE-14, EDGE-26 and EDGE-13: last, and optional for the same reason.
        for (const auto& [index, name, expected, is_choice] :
             {std::tuple{lv2::match_loudness_port(ni, no), "match_loudness",
                         std::array<double, 3>{0, 0, 1}, true},
              std::tuple{lv2::width_port(ni, no), "width",
                         std::array<double, 3>{100, 0, 100 * max_width}, false},
              std::tuple{lv2::report_filter_delay_port(ni, no), "report_filter_delay",
                         std::array<double, 3>{0, 0, 1}, true}}) {
            check(symbol(index) == name && lilv_port_is_a(p, port(index), control) &&
                      lilv_port_is_a(p, port(index), input) && range(index) == expected &&
                      lilv_port_has_property(p, port(index), optional) &&
                      lilv_port_has_property(p, port(index), toggled) == is_choice &&
                      lilv_port_has_property(p, port(index), not_automatic) == is_choice,
                  uri + ": " + name + " is optional control input " + std::to_string(index));
        }
        {
            LilvScalePoints* choices =
                lilv_port_get_scale_points(p, port(lv2::latency_frames_port(ni, no)));
            std::vector<double> values;
            if (choices)
                LILV_FOREACH(scale_points, i, choices) {
                    values.push_back(lilv_node_as_float(
                        lilv_scale_point_get_value(lilv_scale_points_get(choices, i))));
                }
            lilv_scale_points_free(choices);
            std::sort(values.begin(), values.end());
            check(values == std::vector<double>(host_latencies.begin(), host_latencies.end()),
                  uri + ": the Latency choices are host_latencies");
        }
        LilvNodes* writable =
            lilv_world_find_nodes(w, lilv_plugin_get_uri(p), patch_writable, nullptr);
        check(writable && lilv_nodes_size(writable) == 1 &&
                  lilv_node_equals(lilv_nodes_get(writable, lilv_nodes_begin(writable)), filter),
              uri + ": the filter parameter is patch:writable");
        lilv_nodes_free(writable);
        check(lilv_plugin_has_extension_data(p, worker_interface), uri + ": work:interface");
        LilvNodes* required = lilv_plugin_get_required_features(p);
        check(required && lilv_nodes_size(required) == 1 &&
                  std::string(lilv_node_as_uri(
                      lilv_nodes_get(required, lilv_nodes_begin(required)))) == LV2_URID__map,
              uri + ": requires urid:map and nothing else");
        lilv_nodes_free(required);
        check(lilv_plugin_has_extension_data(p, state_interface), uri + ": state:interface");
        // The library agrees with the Turtle about which URI it serves.
        host::Plugin instance(world, p, 48000);
        check(instance.instantiated() && instance.inputs() == ni && instance.outputs() == no &&
                  std::string(lilv_instance_get_uri(instance.instance())) == uri,
              uri + ": instantiates with its own URI");
    }
    // convolver.ttl, which lilv has now loaded for the plug-ins, describes it.
    {
        LilvNode* range = node("http://www.w3.org/2000/01/rdf-schema#range");
        LilvNode* parameter = node(LV2_CORE_PREFIX "Parameter");
        LilvNode* path = node(LV2_ATOM__Path);
        check(lilv_world_ask(w, filter, type, parameter) && lilv_world_ask(w, filter, range, path),
              "the filter parameter is an lv2:Parameter with range atom:Path");
        for (auto* n : {range, parameter, path})
            lilv_node_free(n);
    }
    for (auto* n : {toggled,     not_automatic, enabled,         latency_designation,
                    reports,     audio,         control,         input,
                    output,      optional,      state_interface, worker_interface,
                    atom_port,   patch_message, patch_writable,  minimum_size,
                    filter,      type,          symbol_node,     designation,
                    group_node,  main_input,    main_output,     source,
                    input_group, output_group})
        lilv_node_free(n);
}

// --- Instantiation ----------------------------------------------------------------
void instantiation(host::World& world) {
    const auto* p = world.plugin(2, 2);
    host::Features no_map;
    no_map.map = false;
    {
        // DIAG-1: each refusal says why in the host's log.
        host::Plugin refused(world, p, 48000, no_map);
        check(!refused.instantiated() &&
                  refused.log.contains("", "Convolver: Refused to start an instance at 48000 Hz: "
                                           "the host does not provide the urid:map feature"),
              "refuses to run without urid:map, and says why");
    }
    for (const double rate : {0., -48000., 44100.5, 1e9, std::nan("")}) {
        host::Plugin refused(world, p, rate);
        check(!refused.instantiated() &&
                  refused.log.contains(LV2_LOG__Error, "the sample rate must be a whole number"),
              "refuses a sample rate of " + std::to_string(rate) + ", and says why");
    }
    host::Features plain;
    plain.log = false;
    check(host::Plugin(world, p, 44100, plain).instantiated(), "runs without log:log or options");
}

// --- Status, log and saved state --------------------------------------------------
void status_and_log(host::World& world, const Fixture& f) {
    const auto& a = f.filter;
    const auto label = f.name + ": ";
    auto p = instance(world, a);
    p->activate();
    p->run_empty();
    check(p->latency == latency, label + "latency port reports the default");
    check(p->status == static_cast<float>(lv2::Status::no_filter),
          label + "empty: status no filter");
    check(p->save().properties == 1 && !decode_host_state(p->save().bytes).configuration,
          label + "empty: saves one property with no filter");
    // DIAG-1: a save the host refuses is logged, as hosts may not report it.
    p->store_fails = true;
    check(p->save().status != LV2_STATE_SUCCESS &&
              p->log.contains(LV2_LOG__Error, convolver::save_failure_message),
          label + "failed save is logged");
    p->store_fails = false;

    // A first filter the plug-in can never take (more inputs than any
    // layout has) is refused and saved as a failure.
    check(p->restore(state_of(too_wide(a)), chunk(world)) != LV2_STATE_SUCCESS,
          label + "a first load with too many inputs is rejected");
    p->run_empty();
    check(p->status == static_cast<float>(lv2::Status::load_failed),
          label + "failed first load: status load failed");
    check(p->log.contains(LV2_LOG__Error, "which this plug-in cannot take") &&
              p->log.contains(LV2_LOG__Error, "1 to " +
                                                  std::to_string(identity::max_fixed_channels) +
                                                  " channels on each side"),
          label + "failed first load: the explanation reaches log:log");
    // DIAG-30: the line names the instance, so two instances' lines differ.
    check(p->log.contains(LV2_LOG__Error, "Convolver LV2 #"),
          label + "failed first load: the log line names the instance");
    {
        const auto r = p->failure();
        check(r && r->kind == HostFailureKind::channels && r->request.number == 1 && r->silent &&
                  p->log.contains(LV2_LOG__Error, detail::advice_line(r->message)),
              label + "failed first load: recorded, and the log carries its message");
    }
    {
        const auto s = decode_host_state(p->save().bytes);
        check(s.failed && !s.configuration, label + "failed first load is saved as a failure");
    }
    check(silent(render(*p, f.input, 2000, 300)), label + "failed first load plays silence");

    // PLUG-84 (jrp, 7 December 2026): a filter that only does not suit the
    // instance's rate is kept: silent, Mismatch on the port (LV2-12),
    // explained in log:log, and saved, so saving a session opened at
    // another rate keeps its filter.
    p->log.messages.clear();
    check(p->restore(state_of(wrong_rate(a)), chunk(world)) == LV2_STATE_SUCCESS,
          label + "a first load at the wrong rate is kept");
    p->run_empty();
    check(p->status == static_cast<float>(lv2::Status::mismatch),
          label + "kept wrong rate: status mismatch");
    {
        const auto r = p->failure();
        check(r && r->kind == HostFailureKind::sample_rate && r->request.number == 2 && r->silent,
              label + "kept wrong rate: recorded as the sample rate, silent");
    }
    check(p->log.contains(LV2_LOG__Error, "never resamples") &&
              p->log.contains(LV2_LOG__Error, "saves it with the session"),
          label + "kept wrong rate: explained in log:log");
    {
        // PERF-16: the line ends with how long preparing the filter took,
        // after what the session does with it.
        const std::lock_guard lock(p->log.mutex);
        bool last = false;
        for (const auto& m : p->log.messages) {
            const auto kept = m.text.find("saves it with the session");
            const auto timed = m.text.find(" Preparing it took ");
            last = last || (kept != std::string::npos && timed != std::string::npos &&
                            kept < timed && m.text.find(").") != std::string::npos);
        }
        check(last, label + "kept wrong rate: its preparation time ends the line");
    }
    check(same(decode_host_state(p->save().bytes).configuration, wrong_rate(a)),
          label + "kept wrong rate: saved as the filter");
    check(silent(render(*p, f.input, 2000, 300)), label + "kept wrong rate plays silence");

    check(p->restore(state_of(a), chunk(world)) == LV2_STATE_SUCCESS, label + "valid load");
    p->run_empty();
    check(p->status == static_cast<float>(lv2::Status::running), label + "status running");
    check(!p->failure(), label + "a valid load clears the failure");

    p->log.messages.clear();
    check(p->restore(state_of(too_wide(a)), chunk(world)) != LV2_STATE_SUCCESS,
          label + "replacement with too many inputs is rejected");
    p->run_empty();
    check(p->status == static_cast<float>(lv2::Status::load_failed),
          label + "failed replacement: status load failed");
    check(p->log.contains(LV2_LOG__Error, "the previous filter keeps playing"),
          label + "failed replacement: logged, previous filter kept");
    check(p->failure() && p->failure()->kind == HostFailureKind::channels &&
              p->failure()->request.number == 4 && !p->failure()->silent,
          label + "failed replacement: recorded as channels, not silent");
    p->deactivate();
    p->activate();
    p->run_empty();
    check(p->failure() && p->failure()->request.number == 4 &&
              p->status == static_cast<float>(lv2::Status::load_failed),
          label + "failed replacement: still recorded after reactivation");
    check(same(decode_host_state(p->save().bytes).configuration, a),
          label + "failed replacement: saved state is the running filter");
    // PLUG-39 step 4: with bypass on, the log says what bypass plays, not
    // that the previous filter keeps playing.
    p->enabled = 0.f;
    p->run_empty();
    p->log.messages.clear();
    check(p->restore(state_of(too_wide(a)), chunk(world)) != LV2_STATE_SUCCESS &&
              p->log.contains(LV2_LOG__Error, "the previous filter is kept (bypass is on)") &&
              !p->log.contains(LV2_LOG__Error, "keeps playing"),
          label + "failed replacement while bypassed: logged as playing");
    p->enabled = 1.f;
    p->run_empty();

    p->log.messages.clear();
    check(p->restore(state_of(a), world.urids().map(LV2_ATOM__String)) == LV2_STATE_ERR_BAD_TYPE,
          label + "state of the wrong type is rejected");
    check(p->log.contains(LV2_LOG__Error, "wrong type"), label + "wrong type is logged");
    check(p->failure() && p->failure()->kind == HostFailureKind::state_unreadable &&
              p->failure()->request.number == 6,
          label + "wrong type: recorded as unreadable state");
    const std::vector<std::byte> garbage(40, std::byte{0x5a});
    p->log.messages.clear();
    check(p->restore(garbage, chunk(world)) != LV2_STATE_SUCCESS, label + "corrupt state rejected");
    check(p->log.contains(LV2_LOG__Error, "could not be read"), label + "corrupt state is logged");
    check(p->failure() && p->failure()->kind == HostFailureKind::state_unreadable &&
              p->failure()->request.number == 7,
          label + "corrupt state: recorded as unreadable state");
    const auto newer =
        std::to_array<unsigned char>({0x43, 0x4e, 0x56, 0x53, 9, 0, 0, 0, 0, 0, 0, 0});
    p->log.messages.clear();
    check(p->restore(std::as_bytes(std::span(newer)), chunk(world)) != LV2_STATE_SUCCESS &&
              p->failure() && p->failure()->kind == HostFailureKind::state_newer &&
              p->log.contains(LV2_LOG__Error, "newer version of Convolver"),
          label + "state from a newer Convolver: rejected, recorded and explained");
    check(same(decode_host_state(p->save().bytes).configuration, a),
          label + "rejections keep the running filter saved");
    const auto saved = p->save();
    check(saved.type == chunk(world) && (saved.flags & LV2_STATE_IS_POD) &&
              (saved.flags & LV2_STATE_IS_PORTABLE),
          label + "saved as a portable plain chunk");

    // DIAG-1, jrp's reproduction: extreme but finite input and filter values
    // overflow the output. It is silenced, the status port shows Fault at
    // once, and the worker explains in log:log; loading again clears it.
    auto loud = a;
    for (auto& path : loud.paths)
        for (auto& v : path.impulse)
            v = v != 0 ? std::numeric_limits<float>::max() / 4 : 0.f;
    check(p->restore(state_of(loud), chunk(world)) == LV2_STATE_SUCCESS, label + "loud filter");
    p->log.messages.clear();
    std::vector<float> extreme(f.input.size());
    for (std::size_t i = 0; i < extreme.size(); i += 7)
        extreme[i] = std::numeric_limits<float>::max() / 4;
    const auto overflowed = render(*p, extreme, 2000, 300);
    check(
        std::all_of(overflowed.begin(), overflowed.end(), [](float v) { return std::isfinite(v); }),
        label + "overflowing output is silenced");
    check(p->status == static_cast<float>(lv2::Status::fault), label + "overflow: status fault");
    check(p->log.contains(LV2_LOG__Error, "too large to represent") &&
              p->log.contains(LV2_LOG__Error, "Lower the level going into Convolver"),
          label + "overflow: the worker explains in log:log");
    check(!p->failure(), label + "overflow is not a load failure");
    check(p->restore(state_of(a), chunk(world)) == LV2_STATE_SUCCESS, label + "load after fault");
    p->run_empty();
    check(p->status == static_cast<float>(lv2::Status::running), label + "a load clears Fault");
    {
        // A host whose worker gets round to requests late: however many runs
        // fault, one fault report is queued; once it has run, clean runs
        // queue nothing; a new fault reports again, also after a
        // reactivation that dropped a queued report. (Invalid input, as the
        // loud filter can overflow even on silence, depending on the FFT.)
        host::Features late;
        late.worker = host::Worker::deferred;
        auto d = instance(world, a, late);
        d->activate();
        check(d->restore(state_of(a), chunk(world)) == LV2_STATE_SUCCESS,
              label + "deferred: filter");
        std::vector<float> invalid(f.input.size());
        for (std::size_t i = 0; i < invalid.size(); i += 301)
            invalid[i] = std::numeric_limits<float>::quiet_NaN(); // One per run.
        const std::vector<float> clean(f.input.size());
        static_cast<void>(render(*d, invalid, 2000, 300));
        check(d->status == static_cast<float>(lv2::Status::fault) && d->queued_work() == 1,
              label + "deferred: one fault report however many runs");
        check(d->run_deferred_work() == 1 && d->log.contains(LV2_LOG__Error, "invalid samples"),
              label + "deferred: the report explains");
        static_cast<void>(render(*d, clean, 2000, 300));
        check(d->queued_work() == 0 && d->status == static_cast<float>(lv2::Status::fault),
              label + "deferred: clean runs schedule no more reports");
        static_cast<void>(render(*d, invalid, 2000, 300));
        check(d->queued_work() == 1, label + "deferred: a new fault reports again");
        d->deactivate();
        d->drop_queued_work();
        d->activate();
        static_cast<void>(render(*d, invalid, 2000, 300));
        check(d->queued_work() == 1 && d->run_deferred_work() == 1,
              label + "deferred: a fault after reactivation still reports");
        // LV2-9: freed as JUCE's host does, with a report still queued:
        // cleanup() waits for it, as for a Latency request.
        static_cast<void>(render(*d, invalid, 2000, 300));
        check(d->queued_work() == 1 && d->free_before_queued_work() == 0,
              label + "deferred: cleanup() waits for a queued fault report");
    }

    // Without log:log, messages go to stderr and nothing breaks.
    host::Features quiet;
    quiet.log = false;
    auto q = instance(world, a, quiet);
    check(q->restore(state_of(too_wide(a)), chunk(world)) != LV2_STATE_SUCCESS,
          label + "rejected without log:log too");
    check(q->restore(state_of(wrong_rate(a)), chunk(world)) == LV2_STATE_SUCCESS,
          label + "kept without log:log too");
}

// --- Presets and lilv's state -------------------------------------------------------
void presets(host::World& world, const Fixture& f, const fs::path& tool, const fs::path& work) {
    const auto label = f.name + ": ";
    const auto folder = work / (f.name + ".preset.lv2");
    fs::remove_all(folder);
    const auto tool_path = tool.string();
    const auto command = "\"" + tool_path + "\" --name \"" + f.name + " preset\" \"" +
                         f.source.string() + "\" \"" + folder.string() + "\"";
    if (std::system(command.c_str()) != 0) {
        check(false, label + "convolver-preset wrote no LV2 preset: " + command);
        return;
    }
    // As hosts do: load the bundle, find the plug-in's presets, load the one.
    world.load_bundle(folder);
    LilvNode* preset_class = lilv_new_uri(world.get(), LV2_PRESETS__Preset);
    LilvNodes* related = lilv_plugin_get_related(
        world.plugin(f.filter.input_channels, f.filter.output_channels), preset_class);
    LilvNode* uri =
        lilv_new_file_uri(world.get(), nullptr, (fs::absolute(folder) / "preset.ttl").c_str());
    check(related && lilv_nodes_contains(related, uri), label + "the plug-in lists the preset");
    lilv_world_load_resource(world.get(), uri);
    LilvState* preset = lilv_state_new_from_world(world.get(), world.urids().map_feature(), uri);
    lilv_node_free(uri);
    lilv_nodes_free(related);
    lilv_node_free(preset_class);
    check(preset != nullptr, label + "lilv reads the preset");
    if (!preset)
        return;
    check(std::string(lilv_node_as_uri(lilv_state_get_plugin_uri(preset))) ==
              std::string(identity::lv2_base_uri) + "discrete-" +
                  std::to_string(f.filter.input_channels) + "-" +
                  std::to_string(f.filter.output_channels),
          label + "the preset names the matching plug-in");
    auto p = instance(world, f.filter);
    lilv_state_restore(preset, p->instance(), nullptr, nullptr, 0, nullptr);
    check(same(decode_host_state(p->save().bytes).configuration, f.filter),
          label + "restoring the preset loads its filter");
    p->activate();
    check(matches(
              render(*p, f.input,
                     f.input.size() / f.filter.input_channels + test::tail(f.filter) + 2 * latency,
                     300),
              test::oracle(f.filter, f.input, latency)),
          label + "the preset plays the filter");
    lilv_state_free(preset);

    // lilv saves the instance's state, writes it as Turtle and reads it back.
    const auto get_port = [](const char*, void*, std::uint32_t*, std::uint32_t*) -> const void* {
        return nullptr;
    };
    LilvState* state = lilv_state_new_from_instance(
        p->plugin(), p->instance(), world.urids().map_feature(), nullptr, nullptr, nullptr, nullptr,
        get_port, nullptr, LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE, nullptr);
    check(state != nullptr, label + "lilv saves the instance");
    if (!state)
        return;
    char* text = lilv_state_to_string(world.get(), world.urids().map_feature(),
                                      world.urids().unmap_feature(), state,
                                      "urn:convolver:test-state", nullptr);
    lilv_state_free(state);
    LilvState* reread =
        text ? lilv_state_new_from_string(world.get(), world.urids().map_feature(), text) : nullptr;
    lilv_free(text);
    check(reread != nullptr, label + "lilv reads its saved state back");
    if (!reread)
        return;
    auto q = instance(world, f.filter);
    lilv_state_restore(reread, q->instance(), nullptr, nullptr, 0, nullptr);
    lilv_state_free(reread);
    check(same(decode_host_state(q->save().bytes).configuration, f.filter),
          label + "lilv's saved state restores the filter");
}

bool near(float a, float b) {
    return std::abs(a - b) < 1e-5f;
}
// PERF-55: instances living at the same time are staggered, so two of them
// play the same filter alike only to float rounding, well inside PLUG-2's
// 1e-5; what the checks below tell apart (a restarted tail, another gain)
// differs far more.
bool near(const std::vector<float>& a, const std::vector<float>& b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](float x, float y) { return near(x, y); });
}

// --- Callback sizes -----------------------------------------------------------------
// PLUG-39 step 1b: an LV2 instance's settings are its ports, which the host
// restores, so settings a restored state carries (a VST3 state's) do not
// apply: in Estimated, state whose settings say Set plays exactly as state
// without settings, also when restored while active. CI-77: when the
// estimate was searched for on a thread of its own, the renders parted at a
// block that depended on the scheduler; every figure is now found as the
// filter loads (PLUG-87). The first instance stays alive until the others
// have played, as the figure cache lives in the plug-in's library, which
// lilv unloads with the last instance.
void foreign_settings(host::World& world, const Fixture& f) {
    const auto frames = f.input.size() / f.filter.input_channels;
    const auto restore = [&](host::Plugin& p, const std::optional<HostSettings>& settings) {
        HostState state;
        state.configuration = f.filter;
        state.settings = settings;
        check(p.restore(encode_host_state(state), chunk(world)) == LV2_STATE_SUCCESS,
              f.name + ": state " + (settings ? "with" : "without") + " settings restores");
    };
    const auto estimated = [&] {
        auto p = instance(world, f.filter);
        p->gain_mode = 1; // Estimated.
        return p;
    };
    // Where two renders first part, for the failure message.
    const auto parted = [](const std::vector<float>& a, const std::vector<float>& b) {
        if (a.size() != b.size())
            return " (render lengths: " + std::to_string(a.size()) + " and " +
                   std::to_string(b.size()) + " samples)";
        const auto [ia, ib] = std::ranges::mismatch(a, b);
        if (ia == a.end())
            return std::string();
        return " (at sample " + std::to_string(ia - a.begin()) + ": " + std::to_string(*ia) +
               " against " + std::to_string(*ib) + ")";
    };
    auto first = estimated();
    restore(*first, std::nullopt);
    first->activate();
    const auto started = render(*first, f.input, frames, 256);
    std::vector<float> played[2];
    for (const bool carried : {false, true}) {
        auto p = estimated();
        p->activate();
        restore(*p,
                carried ? std::optional(HostSettings{-12, .5, 0, GainMode::set}) : std::nullopt);
        played[carried] = render(*p, f.input, frames, 256);
    }
    check(std::ranges::any_of(started, [](float v) { return std::abs(v) > 1e-3f; }),
          f.name + ": the filter restored in Estimated plays");
    check(near(played[0], started),
          f.name + ": state restored while active plays as when restored before the activation" +
              parted(played[0], started));
    check(played[1] == played[0],
          f.name + ": settings carried in restored state are ignored, as the ports hold them" +
              parted(played[1], played[0]));
}
void callback_sizes(host::World& world, const Fixture& f) {
    const auto frames =
        f.input.size() / f.filter.input_channels + test::tail(f.filter) + 2 * latency;
    const auto play = [&](std::optional<std::int32_t> max_block, std::size_t block) {
        host::Features features;
        features.max_block = max_block;
        auto p = instance(world, f.filter, features);
        p->restore(state_of(f.filter), chunk(world));
        p->activate();
        return render(*p, f.input, frames, block);
    };
    const auto reference = play(1024, 300);
    check(matches(reference, test::oracle(f.filter, f.input, latency)),
          f.name + ": plays the filter");
    check(play(64, 300) == reference,
          f.name + ": calls longer than maxBlockLength are split exactly");
    check(play(std::nullopt, 300) == reference, f.name + ": no maxBlockLength option");
    check(play(std::nullopt, 10000) == reference,
          f.name + ": calls longer than the default capacity are split exactly");
}

// --- Loading filter files through the worker (LV2-2) --------------------------------
// A 2-in, 2-out instance at 48 kHz and filters that only scale the input, so
// the output of a constant input shows which filter plays: the original at
// 0.5, A at 0.25 and B at 0.75. A crossfade from the original to B never
// goes below 0.5, so any output near 0.25 means A was audible.
struct Files {
    fs::path original, a, b, wrong_rate, wide_ir, missing;
};
void write_impulse(const fs::path& path, int rate, std::size_t channels = 1) {
    fs::remove(path);
    AudioWriter writer(path, {rate, channels}, OutputEncoding{Container::wav, SampleType::float32});
    const std::vector<float> one(channels, 1.f);
    writer.write(one);
    writer.close();
}
void write_text(const fs::path& path, const std::string& text) {
    fs::remove(path);
    std::ofstream out(path);
    out << text;
    if (!out)
        throw std::runtime_error("cannot write " + path.string());
}
// `gain` is the fractional part of the route: "0.25" is input 0 at 0.25.
std::string scaling_cfg(int rate, const std::string& ir, const std::string& gain) {
    return std::to_string(rate) + " 2 2 0\n0 0\n0 0\n" + ir + "\n0\n0" + gain + "\n0\n" + ir +
           "\n0\n1" + gain + "\n1\n";
}
Files worker_files(const fs::path& work) {
    const auto folder = work / "worker";
    fs::create_directories(folder);
    write_impulse(folder / "impulse.wav", 48000);
    write_impulse(folder / "impulse-44.wav", 44100);
    // EDGE-3: a mono IR file plays on each channel, so the file for other
    // channels has three.
    write_impulse(folder / "three.wav", 48000, 3);
    Files f{folder / "original.cfg", folder / "a.cfg",     folder / "b.cfg",
            folder / "44100.cfg",    folder / "three.wav", folder / "missing.cfg"};
    write_text(f.original, scaling_cfg(48000, "impulse.wav", ".5"));
    write_text(f.a, scaling_cfg(48000, "impulse.wav", ".25"));
    write_text(f.b, scaling_cfg(48000, "impulse.wav", ".75"));
    write_text(f.wrong_rate, scaling_cfg(44100, "impulse-44.wav", ".5"));
    fs::remove(f.missing);
    return f;
}

std::unique_ptr<host::Plugin> worker_instance(host::World& world, host::Worker mode) {
    host::Features features;
    features.worker = mode;
    return instance(world, {48000, 2, 2, 0, {}, {}, {}}, features);
}
// Lets the worker finish and its answers arrive, then reads the ports again
// (answers are delivered after a run(), so the second run shows them).
void settle(host::Plugin& p) {
    p.run_empty(); // Sends any message still queued.
    p.wait_for_worker();
    p.run_empty();
    p.run_empty();
}
// An active instance that has loaded, or refused, `file`.
std::unique_ptr<host::Plugin> with_file(host::World& world, host::Worker mode,
                                        const fs::path& file) {
    auto p = worker_instance(world, mode);
    p->activate();
    p->set_filter(file.string());
    settle(*p);
    return p;
}
// Chooses `file` and returns once the worker's load of it has reached `point`,
// where it waits for resume().
void hold_at(host::Plugin& p, lv2::WorkerPoint point, const fs::path& file) {
    p.pause_at(point);
    p.set_filter(file.string());
    p.run_empty();
    p.wait_until_paused();
}
float status_of(host::Plugin& p) {
    p.run_empty();
    return p.status;
}
constexpr float as_float(lv2::Status s) {
    return static_cast<float>(s);
}
// Plays a constant 1 on both inputs; returns output channel 0.
std::vector<float> play_constant(host::Plugin& p, std::size_t frames) {
    const std::vector<float> ones(frames * 2, 1.f);
    const auto out = render(p, ones, frames, 256);
    std::vector<float> left(frames);
    for (std::size_t t = 0; t < frames; ++t)
        left[t] = out[t * 2];
    return left;
}
std::string saved_path(host::Plugin& p) {
    return p.save().path();
}
// The path that patch:Get reports now.
std::string reported(host::Plugin& p) {
    p.notified.clear();
    p.get_filter();
    p.run_empty();
    return p.notified.empty() ? "<none>" : p.notified.back();
}

// ROBUST-30: the host accepted the request but has no room for its answer.
// It never calls work_response() for that answer.
void refused_responses(host::World& world, const fs::path& work) {
    using host::Worker;
    using lv2::Status;
    const auto files = worker_files(work);
    const auto a = files.a.string(), b = files.b.string();
    for (const auto mode : {Worker::deferred, Worker::threaded, Worker::synchronous}) {
        auto p = worker_instance(world, mode);
        p->activate();
        p->responses_fail = true;
        const auto load = [&](const std::string& path) {
            p->notified.clear();
            p->set_filter(path);
            p->run_empty();
            if (mode == Worker::deferred)
                check(p->run_deferred_work() == 1, "host accepted the request");
            else if (mode == Worker::threaded)
                p->wait_for_worker();
            p->run_empty();
        };
        load(a);
        check(p->responses_delivered() == 0 && p->status == as_float(Status::running) &&
                  p->notified == std::vector{a} && reported(*p) == a && saved_path(*p) == a,
              "refused answer: status, notification, patch:Get and save agree on A");
        load(files.missing.string());
        check(p->status == as_float(Status::load_failed) && p->notified == std::vector{a} &&
                  reported(*p) == a && saved_path(*p) == a &&
                  near(play_constant(*p, 2048).back(), .25f),
              "refused failure answer: A still plays and is named again");
    }

    auto p = worker_instance(world, Worker::deferred);
    p->activate();
    p->responses_fail = true;
    p->set_filter(a);
    p->run_empty();
    p->run_deferred_work();
    p->set_filter(b);
    p->run_empty();
    check(p->status == as_float(Status::loading) && reported(*p) == a,
          "refused answer for A does not settle B while it is queued");
    p->run_deferred_work();
    check(p->restore_empty() == LV2_STATE_SUCCESS && status_of(*p) == as_float(Status::no_filter) &&
              reported(*p).empty() && saved_path(*p).empty(),
          "restore supersedes B even when its answer was refused");

    // Both answers are refused before run() can take either. The older
    // request is worked last, after the newest has already installed B.
    p->set_filter(a);
    p->set_filter(b);
    p->run_empty();
    check(p->run_deferred_work(2, true) == 2 && status_of(*p) == as_float(Status::running) &&
              reported(*p) == b && saved_path(*p) == b &&
              near(play_constant(*p, 2048).back(), .75f),
          "a late refused answer cannot replace the newest one");
}

void worker_loads(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    const auto original = files.original.string(), a = files.a.string(), b = files.b.string();
    using host::Worker;
    using lv2::Status;
    using lv2::WorkerPoint;

    // Every way a host runs the worker gives the same end state.
    for (const auto mode : {Worker::threaded, Worker::synchronous, Worker::immediate}) {
        const auto label =
            std::string("worker mode ") + std::to_string(static_cast<int>(mode)) + ": ";
        auto p = worker_instance(world, mode);
        p->activate();
        p->set_filter(original);
        p->run_empty();
        check(p->status == as_float(mode == Worker::immediate ? Status::running : Status::loading),
              label + "status while the request is outstanding");
        settle(*p);
        check(p->status == as_float(Status::running), label + "status running after the load");
        check(!p->notified.empty() && p->notified.back() == original,
              label + "patch:Set on the notify port names the loaded file");
        check(reported(*p) == original, label + "patch:Get names the loaded file");
        check(saved_path(*p) == original, label + "save() stores the file's path");
        const auto out = play_constant(*p, 2048);
        check(near(out[300], .5f) && near(out.back(), .5f),
              label + "the file's filter plays (installed directly before any audio)");
        p->set_filter(b);
        play_constant(*p, 256);
        settle(*p);
        const auto after = play_constant(*p, 4096);
        check(near(after.back(), .75f) &&
                  std::all_of(after.begin(), after.end(),
                              [](float v) { return v > .5f - 1e-5f && v < .75f + 1e-5f; }),
              label + "a second file crossfades in");
        check(reported(*p) == b && saved_path(*p) == b, label + "the path follows the new file");
        // EDGE-4: a file that lasts half a second waits as long, and the
        // host's log says when it plays.
        const auto later = files.b.parent_path() / "later.cfg";
        auto delayed = scaling_cfg(48000, "impulse.wav", ".5");
        delayed.replace(delayed.find("0 0"), 3, "500 500");
        write_text(later, delayed);
        p->set_filter(later.string());
        play_constant(*p, 256);
        settle(*p);
        check(p->log.contains(LV2_LOG__Note, "The new filter plays in 0.5 s"),
              label + "the log says when a file loaded during playback plays");
        check(near(play_constant(*p, 20480).back(), .75f) &&
                  near(play_constant(*p, 4096).back(), .5f),
              label + "the file before plays until then");
    }

    // Loading while inactive: the next activation installs it.
    {
        auto p = worker_instance(world, Worker::threaded);
        p->set_filter(original);
        p->run_empty(); // Hosts may run the atom ports' messages only while active; we do not mind.
        settle(*p);
        p->activate();
        check(near(play_constant(*p, 1024)[300], .5f), "a file loaded while inactive plays");
    }

    // Failures: each is recorded, logged, shown, and leaves the original playing.
    {
        auto p = with_file(world, Worker::threaded, files.missing);
        check(p->status == as_float(Status::load_failed), "missing file: status load failed");
        // LV2-14: unasked, the notify port names the file that plays (none
        // yet), so a host's chooser leaves the refused file.
        check(!p->notified.empty() && p->notified.back().empty(),
              "missing file as the first load: the notify port names no file");
        auto r = p->failure();
        check(r && r->kind == HostFailureKind::filter_file && r->silent &&
                  r->request.source == HostFilterSource::file &&
                  r->request.path == files.missing.string() &&
                  p->log.contains(LV2_LOG__Error, detail::advice_line(r->message)) &&
                  r->message.problem.find("missing.cfg") != std::string::npos,
              "missing file: recorded as filter_file and logged with its path");
        check(silent(play_constant(*p, 1024)), "missing file as the first load plays silence");
        check(decode_host_state(p->save().bytes).failed && saved_path(*p).empty(),
              "missing file as the first load is saved as a failure, with no path");
        p->set_filter(original);
        settle(*p);
        check(p->status == as_float(Status::running) && !p->failure(),
              "a good file after a failure clears it");
        for (const auto& [path, kind, what] :
             {std::tuple{files.wrong_rate.string(), HostFailureKind::sample_rate, "44100"},
              std::tuple{files.wide_ir.string(), HostFailureKind::channels, "3 channels"},
              std::tuple{files.missing.string(), HostFailureKind::filter_file, "missing"}}) {
            p->log.messages.clear();
            p->notified.clear();
            p->set_filter(path);
            settle(*p);
            r = p->failure();
            check(!p->notified.empty() && p->notified.back() == original,
                  "failed replacement with " + path +
                      ": the notify port names the original, unasked");
            check(p->status == as_float(Status::load_failed) && r && r->kind == kind &&
                      !r->silent &&
                      p->log.contains(LV2_LOG__Error, "the previous filter keeps playing") &&
                      p->log.contains(LV2_LOG__Error, what),
                  "failed replacement with " + path + ": recorded, explained, original kept");
            // The refused file's own rate or counts are recorded for the short
            // status text, and the advice is not the command line's (jrp's
            // GarageBand run of the Audio Unit, which shares this step) and
            // names no window, as LV2 has none.
            check((kind != HostFailureKind::sample_rate || r->sample_rate == 44100) &&
                      (kind != HostFailureKind::channels || (r->inputs == 3 && r->outputs == 3)) &&
                      detail::advice_text(r->message).find("--") == std::string::npos &&
                      detail::advice_text(r->message).find("window") == std::string::npos,
                  "failed replacement with " + path + ": its rate and counts, host advice");
            check(near(play_constant(*p, 1024).back(), .5f) && reported(*p) == original &&
                      saved_path(*p) == original,
                  "failed replacement with " + path + ": the original plays and is reported");
        }
        // A path longer than the plug-in takes.
        p->set_filter(std::string(lv2::max_path_bytes + 10, 'x'));
        settle(*p);
        r = p->failure();
        check(p->status == as_float(Status::load_failed) && r &&
                  r->kind == HostFailureKind::filter_file &&
                  r->message.problem.find("longer than") != std::string::npos,
              "too long a path: load failed, explained");
        // An atom:String value is accepted too.
        p->set_filter(b, world.urids().map(LV2_ATOM__String));
        settle(*p);
        check(p->status == as_float(Status::running) && reported(*p) == b,
              "a path sent as atom:String loads");
    }

    // No worker: the request fails at once, and the next control call
    // explains why.
    {
        auto p = worker_instance(world, Worker::none);
        p->activate();
        p->set_filter(original);
        p->run_empty();
        check(p->status == as_float(Status::load_failed), "no worker: status load failed at once");
        check(!p->notified.empty() && p->notified.back().empty(),
              "no worker: the notify port names no file, unasked");
        p->save();
        const auto r = p->failure();
        check(r && r->kind == HostFailureKind::filter_file &&
                  p->log.contains(LV2_LOG__Error, "worker thread"),
              "no worker: recorded and explained at the next control call");
    }

    // Rapid loads coalesce to the newest.
    {
        auto p = worker_instance(world, Worker::threaded);
        p->activate();
        for (int i = 0; i < 6; ++i) {
            p->set_filter(i % 2 ? a : original);
            if (i == 3)
                p->set_filter(files.missing.string());
            p->run_empty();
        }
        p->set_filter(b);
        p->run_empty();
        settle(*p);
        check(p->status == as_float(Status::running) && !p->failure() && reported(*p) == b &&
                  saved_path(*p) == b,
              "rapid loads: the newest wins");
        check(near(play_constant(*p, 4096).back(), .75f), "rapid loads: the newest plays");
    }

    // The preparation window (the plan's regression tests). A is paused
    // inside work() while B is requested.
    const auto with_original = [&] {
        auto p = with_file(world, Worker::threaded, original);
        play_constant(*p, 1024);
        return p;
    };
    // jrp's review of 0.4.43: run() goes on while the worker prepares a
    // replacement. A fault in that window is explained in the log, but not
    // shown as Fault against the filter that replaces it.
    {
        auto p = with_original();
        p->log.messages.clear();
        hold_at(*p, WorkerPoint::prepared, a);
        std::vector<float> invalid(2 * 256);
        invalid[0] = std::numeric_limits<float>::quiet_NaN();
        static_cast<void>(render(*p, invalid, 256, 256));
        p->resume();
        settle(*p);
        static_cast<void>(play_constant(*p, 2048));
        settle(*p);
        check(p->status == as_float(Status::running) && reported(*p) == a,
              "a fault while the replacement was prepared shows as Fault against it");
        check(p->log.contains(LV2_LOG__Error, "invalid samples") &&
                  p->log.contains(LV2_LOG__Error, "around a filter change") &&
                  !p->log.contains(LV2_LOG__Error, "status shows Audio fault"),
              "a fault while the replacement was prepared is not explained as around a filter "
              "change");
    }
    const auto never_a = [](const std::vector<float>& out) {
        return std::all_of(out.begin(), out.end(), [](float v) { return v > .5f - 1e-5f; });
    };
    for (const bool b_valid : {true, false}) {
        const auto label =
            std::string("paused after preparation, B ") + (b_valid ? "valid" : "invalid") + ": ";
        auto p = with_original();
        hold_at(*p, WorkerPoint::prepared, a);
        p->pause_at(WorkerPoint::prepared); // B pauses too, so A's answer arrives first.
        p->set_filter(b_valid ? b : files.missing.string());
        auto out = play_constant(*p, 512);
        p->resume(); // A is superseded at its last check.
        if (b_valid)
            p->wait_until_paused();
        else
            p->wait_for_worker(); // B fails before preparation.
        auto more = play_constant(*p, 512);
        out.insert(out.end(), more.begin(), more.end());
        check(!b_valid || p->status == as_float(Status::loading),
              label + "A's answer leaves the status at loading");
        check(reported(*p) == original, label + "A's answer leaves the path alone");
        if (b_valid)
            p->resume();
        settle(*p);
        more = play_constant(*p, 4096);
        out.insert(out.end(), more.begin(), more.end());
        check(never_a(out), label + "A is never audible");
        if (b_valid) {
            check(near(out.back(), .75f) && p->status == as_float(Status::running) &&
                      reported(*p) == b && saved_path(*p) == b,
                  label + "B plays, and the status and path follow it");
        } else {
            check(near(out.back(), .5f) && p->status == as_float(Status::load_failed) &&
                      reported(*p) == original && saved_path(*p) == original,
                  label + "the original keeps playing, status load failed, path original");
        }
    }
    for (const bool b_valid : {true, false}) {
        const auto label =
            std::string("paused after the last check, B ") + (b_valid ? "valid" : "invalid") + ": ";
        auto p = with_original();
        hold_at(*p, WorkerPoint::checked, a);
        p->pause_at(WorkerPoint::prepared);
        p->set_filter(b_valid ? b : files.missing.string());
        play_constant(*p, 512);
        p->resume(); // A is published.
        if (b_valid)
            p->wait_until_paused();
        else
            p->wait_for_worker();
        p->notified.clear();
        p->run_empty();
        p->run_empty();
        check(!b_valid || p->status == as_float(Status::loading),
              label + "A's answer leaves the status at loading");
        check(!p->notified.empty() && p->notified.front() == a,
              label + "A's answer sends patch:Set with A's path");
        if (b_valid)
            p->resume();
        settle(*p);
        const auto out = play_constant(*p, 4096);
        if (b_valid) {
            check(near(out.back(), .75f) && p->status == as_float(Status::running) &&
                      reported(*p) == b && saved_path(*p) == b,
                  label + "B plays, and the status and path follow it");
        } else {
            check(near(out.back(), .25f) && p->status == as_float(Status::load_failed) &&
                      reported(*p) == a && saved_path(*p) == a,
                  label + "A keeps playing, status load failed, path A");
        }
    }
    {
        // A fails to read, but B was requested meanwhile: A's failure is never
        // recorded, so it neither silences the empty instance nor is logged.
        const std::string label = "A's read fails after B is requested: ";
        auto p = worker_instance(world, Worker::threaded);
        p->activate();
        hold_at(*p, WorkerPoint::read, files.missing);
        p->pause_at(WorkerPoint::prepared);
        p->set_filter(b);
        auto out = play_constant(*p, 512);
        p->resume();            // A is superseded before anything is recorded.
        p->wait_until_paused(); // B, after its preparation.
        auto more = play_constant(*p, 512);
        out.insert(out.end(), more.begin(), more.end());
        // (After the first block, which fades in from activation.)
        check(std::all_of(out.begin() + 256, out.end(), [](float v) { return near(v, 1.f); }) &&
                  p->status == as_float(Status::loading),
              label + "the empty instance passes audio through while B loads");
        p->resume();
        settle(*p);
        bool logged = false;
        for (const auto& m : p->log.messages)
            logged = logged || m.text.find(files.missing.filename().string()) != std::string::npos;
        check(!logged && !p->failure(), label + "A's failure is neither logged nor recorded");
        check(near(play_constant(*p, 4096).back(), .75f) &&
                  p->status == as_float(Status::running) && reported(*p) == b,
              label + "B plays");
    }
    {
        const std::string label = "scheduling failure for B while A is paused after its check: ";
        auto p = with_original();
        hold_at(*p, WorkerPoint::checked, a);
        p->scheduling_fails = true;
        p->set_filter(b);
        p->run_empty();
        check(p->status == as_float(Status::load_failed), label + "load failed at once");
        p->scheduling_fails = false;
        p->notified.clear();
        p->resume();
        settle(*p);
        check(!p->notified.empty() && p->notified.front() == a && reported(*p) == a,
              label + "the path follows A when A's answer arrives");
        check(p->status == as_float(Status::load_failed), label + "the status stays load failed");
        p->save(); // The next control call records B's failure.
        const auto r = p->failure();
        check(r && r->kind == HostFailureKind::filter_file &&
                  p->log.contains(LV2_LOG__Error, "worker queue was full") &&
                  near(play_constant(*p, 4096).back(), .25f),
              label + "B's failure is recorded and explained; A plays");
    }
    {
        const std::string label = "restore with an answer outstanding: ";
        auto p = with_original();
        p->set_filter(a);
        p->run_empty();
        p->wait_for_worker(); // A is installed; its answer is not yet delivered.
        // restore() runs between run() calls, and A's answer comes after it.
        check(p->restore(state_of(load_configuration(files.b)), chunk(world)) == LV2_STATE_SUCCESS,
              label + "restored");
        p->notified.clear();
        p->run_empty();
        p->run_empty();
        check(p->status == as_float(Status::running), label + "status from the restore");
        check(reported(*p).empty() && saved_path(*p).empty(),
              label + "the path is the restored state's (none), not A's");
        check(near(play_constant(*p, 4096).back(), .75f), label + "the restored filter plays");
    }

    // Restore while a load is queued or in progress: restore() waits for
    // work() and is the newer request either way.
    for (int i = 0; i < 4; ++i) {
        auto p = with_original();
        // Read before the load starts: this program has its own copy of the
        // reader, and libsndfile's globals are not guarded across copies.
        const auto state = state_of(load_configuration(files.b));
        p->set_filter(a);
        p->run_empty();
        check(p->restore(state, chunk(world)) == LV2_STATE_SUCCESS,
              "restore during a load: restored");
        settle(*p);
        check(p->status == as_float(Status::running) && reported(*p).empty() &&
                  saved_path(*p).empty() && near(play_constant(*p, 4096).back(), .75f),
              "restore during a load: the restored filter wins");
    }

    // Saving on another thread while files load: each save is whole, its
    // filter and path from the same load.
    {
        auto p = with_file(world, Worker::threaded, original);
        const std::vector<std::pair<std::string, Configuration>> known{
            {original, load_configuration(files.original)},
            {a, load_configuration(files.a)},
            {b, load_configuration(files.b)}};
        std::atomic<bool> done{false};
        std::atomic<int> saves{0};
        int inconsistent = 0;
        std::thread saver([&] {
            while (!done.load()) {
                const auto saved = p->save();
                const auto chosen = saved.path();
                const auto s = decode_host_state(saved.bytes);
                bool ok = false;
                for (const auto& [path, c] : known)
                    ok = ok || (path == chosen && same(s.configuration, c));
                inconsistent += ok ? 0 : 1;
                ++saves;
            }
        });
        // Start loading only once the saver is running: a busy machine may
        // otherwise not schedule it until every load has finished (seen in
        // the Linux candidate on 10 November 2026: 0 saves).
        while (saves.load() == 0)
            std::this_thread::yield();
        // And go on until it has saved during them, however it is scheduled.
        const int before = saves.load();
        for (int k = 0; k < 30 || saves.load() < before + 3; ++k) {
            p->set_filter(k % 3 == 0 ? a : k % 3 == 1 ? b : original);
            play_constant(*p, 256);
        }
        p->wait_for_worker();
        done = true;
        saver.join();
        check(inconsistent == 0, "saving during loads: " + std::to_string(inconsistent) + " of " +
                                     std::to_string(saves.load()) + " saves mixed two loads");
    }

    // Cleanup and deactivation with work outstanding.
    for (int i = 0; i < 4; ++i) {
        auto p = worker_instance(world, Worker::threaded);
        p->activate();
        for (int k = 0; k < 4; ++k) {
            p->set_filter(k % 2 ? a : b);
            p->run_empty();
        }
        if (i % 2)
            p->deactivate();
        // The destructor deactivates, stops the worker and cleans up.
    }

    // PLUG-21 (jrp's review of db54160): deactivation and teardown at each stage
    // of a load, chosen by the worker's pause points rather than left to
    // chance as in the loop above. A is held at `point` while the original
    // plays; the host deactivates on another thread, and the held work is
    // released only once deactivate() has signalled, from inside, that it
    // found work() holding the lock and is waiting for it (jrp's review of
    // 5f47ecb: otherwise the worker could finish before deactivation began).
    // A watchdog stops the test, naming the stage, if a step never finishes.
    const auto held_while_deactivating = [](host::Plugin& p, std::future<void>& deactivated,
                                            const std::string& label) {
        finish_within(std::async(std::launch::async, [&p] { p.wait_until_deactivation_waits(); }),
                      label + "deactivation reaching the held work");
        check(deactivated.wait_for(std::chrono::seconds(0)) != std::future_status::ready,
              label + "deactivation returned while work() held the lock");
    };
    const std::pair<WorkerPoint, const char*> points[] = {
        {WorkerPoint::read, "read"},
        {WorkerPoint::prepared, "prepared"},
        {WorkerPoint::checked, "checked"},
    };
    for (const auto& [point, name] : points) {
        const std::string label = std::string("deactivated with A held at ") + name + ": ";
        auto p = with_original();
        hold_at(*p, point, a);
        check(near(play_constant(*p, 1024).back(), .5f),
              label + "the original plays while A is held");
        auto* host = p.get();
        auto deactivated = std::async(std::launch::async, [host] { host->deactivate(); });
        held_while_deactivating(*p, deactivated, label);
        p->resume();
        finish_within(std::move(deactivated), label + "deactivation");
        finish_within(std::async(std::launch::async, [host] { host->wait_for_worker(); }),
                      label + "the worker");
        p->activate();
        settle(*p);
        const auto out = play_constant(*p, 1024);
        check(near(out[300], .25f) && near(out.back(), .25f), label + "reactivated, A plays");
        check(p->status == as_float(Status::running) && reported(*p) == a && saved_path(*p) == a,
              label + "the status, path and saved state follow A");
    }
    // Closing at each stage: A held, B queued behind it; the host deactivates,
    // the held work is released, and the instance is destroyed (its worker
    // stops, A's answer is never delivered, and B is dropped or finishes
    // before cleanup()). The sanitizer build checks that nothing is used after
    // it is freed or leaks.
    for (const auto& [point, name] : points) {
        const std::string label = std::string("closed with A held at ") + name + ": ";
        auto p = with_original();
        hold_at(*p, point, a);
        p->set_filter(b);
        p->run_empty();
        auto* host = p.get();
        auto deactivated = std::async(std::launch::async, [host] { host->deactivate(); });
        held_while_deactivating(*p, deactivated, label);
        p->resume();
        finish_within(std::move(deactivated), label + "deactivation");
        finish_within(std::async(std::launch::async, [&p] { p.reset(); }), label + "teardown");
    }
    // A host that drops queued work on deactivation: the original keeps
    // playing and stays the saved filter. The status port stays at Loading
    // for the dropped request until another load is answered; this does not
    // check it (LV2-8 found no host that drops requests and reactivates).
    {
        const std::string label = "a load dropped at deactivation: ";
        auto p = worker_instance(world, Worker::deferred);
        p->activate();
        p->set_filter(original);
        p->run_empty();
        p->run_deferred_work();
        p->run_empty();
        p->run_empty();
        p->set_filter(a);
        p->run_empty();
        check(p->queued_work() == 1 && p->status == as_float(Status::loading),
              label + "A is queued");
        p->deactivate();
        p->drop_queued_work();
        p->activate();
        p->run_empty();
        p->run_empty();
        check(near(play_constant(*p, 1024)[300], .5f), label + "the original plays");
        check(reported(*p) == original && saved_path(*p) == original,
              label + "the path and saved state stay the original");
    }
}

// PLUG-39 step 1b (jrp, 13 November 2026): a file chosen again whose filter
// is the one playing keeps it and its history, as in VST3 and the Audio
// Unit, so the tail rings on as if nothing had arrived; the decoded filter
// decides, never the name, so a file of the same name whose contents
// changed loads as any other.
void rechosen_files(host::World& world, const fs::path& work) {
    const auto folder = work / "rechosen";
    fs::create_directories(folder);
    {
        // A 0.1 s moving average: the tail falls for 4800 frames after the
        // input stops.
        fs::remove(folder / "tail.wav");
        AudioWriter writer(folder / "tail.wav", {48000, 1},
                           OutputEncoding{Container::wav, SampleType::float32});
        const std::vector<float> average(4800, 1.f / 4800);
        writer.write(average);
        writer.close();
    }
    const auto file = folder / "tail.cfg";
    write_text(file, scaling_cfg(48000, "tail.wav", ".5"));
    const auto path = file.string();
    using host::Worker;
    auto chosen_again = worker_instance(world, Worker::threaded);
    auto untouched = worker_instance(world, Worker::threaded);
    const std::vector<float> silence(4096 * 2, 0.f);
    for (auto* p : {chosen_again.get(), untouched.get()}) {
        p->activate();
        p->set_filter(path);
        settle(*p);
        play_constant(*p, 6000);
        render(*p, silence, 1024, 256); // The input stops; the tail rings.
    }
    chosen_again->set_filter(path);
    settle(*chosen_again);
    const auto kept = render(*chosen_again, silence, 4096, 256);
    const auto reference = render(*untouched, silence, 4096, 256);
    check(kept[0] > .1f && near(kept, reference),
          "re-choosing the playing file keeps its tail ringing as if nothing arrived (first " +
              std::to_string(kept[0]) + ", uninterrupted " + std::to_string(reference[0]) + ")");
    check(chosen_again->status == as_float(lv2::Status::running) && !chosen_again->failure() &&
              reported(*chosen_again) == path && saved_path(*chosen_again) == path,
          "re-choosing the playing file: running, reported and saved as before");
    // The same name with other contents is another filter.
    write_text(file, scaling_cfg(48000, "tail.wav", ".25"));
    chosen_again->set_filter(path);
    play_constant(*chosen_again, 256);
    settle(*chosen_again);
    const auto changed = play_constant(*chosen_again, 8192);
    check(std::abs(changed.back() - .25f) < 1e-3f,
          "a file of the same name with changed contents loads: " + std::to_string(changed.back()));
}

// PLUG-12 (jrp's review of 6920a45): a filter file whose filter the saved
// state cannot hold is refused when it is chosen, not accepted and then
// lost when the host saves. Two paths of 8,388,608 samples are 16,777,216 in
// all, just over the limit; the refusal keeps the working filter, its path
// and its saved bytes, and an empty instance's first load fails into silence.
void oversized_files(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    const auto folder = work / "oversized";
    fs::create_directories(folder);
    {
        fs::remove(folder / "long.wav");
        AudioWriter writer(folder / "long.wav", {48000, 1},
                           OutputEncoding{Container::wav, SampleType::float32});
        std::vector<float> chunk(1 << 16, 0.f);
        chunk[0] = 1;
        for (int i = 0; i < 128; ++i) {
            writer.write(chunk);
            chunk[0] = 0;
        }
        writer.close();
    }
    const auto oversized = (folder / "long.cfg").string();
    write_text(oversized, scaling_cfg(48000, "long.wav", ".5"));
    using lv2::Status;
    const auto refused = [&](host::Plugin& p, bool silent, const std::string& label) {
        p.log.messages.clear();
        p.set_filter(oversized);
        settle(p);
        const auto r = p.failure();
        check(p.status == as_float(Status::load_failed) && r &&
                  r->kind == HostFailureKind::too_large && r->silent == silent &&
                  r->message.problem.find("too large to save") != std::string::npos &&
                  p.log.contains(LV2_LOG__Error, "too large to save"),
              label + "refused as too large to save, and explained");
    };
    {
        auto p = with_file(world, host::Worker::threaded, files.original);
        const auto before = p->save().bytes;
        refused(*p, false, "oversized replacement: ");
        check(near(play_constant(*p, 1024).back(), .5f) &&
                  reported(*p) == files.original.string() &&
                  saved_path(*p) == files.original.string() && p->save().bytes == before,
              "oversized replacement: the original plays and saves as before");
    }
    {
        auto p = worker_instance(world, host::Worker::threaded);
        p->activate();
        refused(*p, true, "oversized first load: ");
        check(silent(play_constant(*p, 1024)) && decode_host_state(p->save().bytes).failed &&
                  saved_path(*p).empty(),
              "oversized first load: plays silence and saves as a failed load");
    }
    fs::remove(folder / "long.wav");
}

// ROBUST-18: control messages whose sizes claim more than the host's buffer
// holds, each the last bytes of a buffer of exactly their size, so that a
// read beyond what they declare reads beyond the allocation (AddressSanitizer
// stops the test). None loads a file; the filter that plays plays on, and a
// well-formed message afterwards still works.
void damaged_messages(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    auto& u = world.urids();
    const auto put = [](std::vector<std::uint8_t>& out, std::uint32_t value) {
        for (int i = 0; i < 4; ++i)
            out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    };
    // A sequence of one event whose body is an atom of `type` that claims
    // `size` bytes and holds `contents`, which may be fewer.
    const auto sequence = [&](LV2_URID type, std::uint32_t size,
                              const std::vector<std::uint8_t>& contents) {
        std::vector<std::uint8_t> out;
        const auto events = static_cast<std::uint32_t>(sizeof(LV2_Atom_Sequence_Body) + 8 +
                                                       sizeof(LV2_Atom) + contents.size());
        put(out, events);
        put(out, u.map(LV2_ATOM__Sequence));
        put(out, 0); // unit
        put(out, 0); // pad
        put(out, 0); // frames, low
        put(out, 0); // frames, high
        put(out, size);
        put(out, type);
        out.insert(out.end(), contents.begin(), contents.end());
        return out;
    };
    const LV2_URID object = u.map(LV2_ATOM__Object), set = u.map(LV2_PATCH__Set),
                   property = u.map(LV2_PATCH__property), value = u.map(LV2_PATCH__value),
                   urid = u.map(LV2_ATOM__URID), path = u.map(LV2_ATOM__Path),
                   key = u.map(host::filter_uri().c_str());
    std::vector<std::vector<std::uint8_t>> damaged;
    // An object too short to hold its own type.
    {
        std::vector<std::uint8_t> c;
        put(c, 0); // id, and no otype
        damaged.push_back(sequence(object, 4, c));
    }
    // patch:Set whose path claims 4,096 bytes and holds 8 with no NUL; the
    // object's own size ends where the bytes do.
    {
        std::vector<std::uint8_t> c;
        put(c, 0);
        put(c, set);
        put(c, property);
        put(c, 0);
        put(c, 4);
        put(c, urid);
        put(c, key);
        put(c, 0); // pad to 8
        put(c, value);
        put(c, 0);
        put(c, 4096);
        put(c, path);
        for (const char ch : std::string("abcdefgh"))
            c.push_back(static_cast<std::uint8_t>(ch));
        damaged.push_back(sequence(object, static_cast<std::uint32_t>(c.size()), c));
    }
    // patch:Set whose property is a URID atom of no bytes, at the very end.
    {
        std::vector<std::uint8_t> c;
        put(c, 0);
        put(c, set);
        put(c, property);
        put(c, 0);
        put(c, 0);
        put(c, urid);
        damaged.push_back(sequence(object, static_cast<std::uint32_t>(c.size()), c));
    }
    auto p = with_file(world, host::Worker::threaded, files.original);
    for (std::size_t i = 0; i < damaged.size(); ++i) {
        p->log.messages.clear();
        p->send_raw(damaged[i]);
        settle(*p);
        check(near(play_constant(*p, 1024).back(), .5f) &&
                  reported(*p) == files.original.string() && p->log.messages.empty(),
              "damaged message " + std::to_string(i + 1) + " changed the filter or was logged");
    }
    p->set_filter(files.a.string());
    settle(*p);
    check(near(play_constant(*p, 1024).back(), .25f) && reported(*p) == files.a.string(),
          "a well-formed message after damaged ones did not load");
}

// --- Expectations from the shared contract and the LV2 specification -------------
// Found in jrp's review of 0.4.30, where tests had followed the implementation.

// Shared contract, "Loading and failure": a first filter that cannot be used
// plays silence, never unfiltered audio, and a rejected replacement keeps the
// working filter. When run() itself refuses a file (no worker, or the host
// cannot queue it), the silence starts at once: no control call need follow.
void refused_first_loads(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    using host::Worker;
    using lv2::Status;
    const auto all_zero_from = [](const std::vector<float>& out, std::size_t from) {
        return std::all_of(out.begin() + static_cast<std::ptrdiff_t>(from), out.end(),
                           [](float v) { return v == 0; });
    };
    for (const bool no_worker : {true, false}) {
        const auto label =
            std::string(no_worker ? "no worker" : "worker queue full") + ", first load: ";
        auto p = worker_instance(world, no_worker ? Worker::none : Worker::threaded);
        p->scheduling_fails = !no_worker;
        p->activate();
        check(near(play_constant(*p, 1024).back(), 1.f), label + "empty instance plays identity");
        p->set_filter(files.original.string());
        // Only audio from here on: no save, restore or other control call.
        const auto out = play_constant(*p, 4096);
        check(all_zero_from(out, 64) && out.front() <= 1.f,
              label + "silent within 64 frames of the refusal, without a control call");
        check(p->status == as_float(Status::load_failed), label + "status load failed");
        check(all_zero_from(play_constant(*p, 4096), 0), label + "stays silent");
        // A failed load with no filter kept has no dry signal (PLUG-23, jrp,
        // 7 November 2026), so bypass plays silence too.
        p->enabled = 0;
        check(all_zero_from(play_constant(*p, 2048), 0), label + "bypass passes the input");
        p->enabled = 1;
        check(all_zero_from(play_constant(*p, 2048), 0), label + "silent again after bypass");
        // The next control call records it; the instance stays silent, also
        // after a restart.
        check(decode_host_state(p->save().bytes).failed && p->failure() && p->failure()->silent,
              label + "recorded and saved as a failed first load");
        check(all_zero_from(play_constant(*p, 2048), 0), label + "silent after the record");
        p->deactivate();
        p->activate();
        check(all_zero_from(play_constant(*p, 2048), 0), label + "silent after a restart");
        // A filter accepted later plays; the refusal does not outlive it.
        check(p->restore(state_of(load_configuration(files.b)), chunk(world)) == LV2_STATE_SUCCESS,
              label + "a later restore is accepted");
        check(near(play_constant(*p, 4096).back(), .75f), label + "the restored filter plays");
    }
    // A refusal while a filter plays keeps it playing.
    for (const bool no_worker : {true, false}) {
        const auto label =
            std::string(no_worker ? "no worker" : "worker queue full") + ", replacement: ";
        auto p = worker_instance(world, no_worker ? Worker::none : Worker::threaded);
        check(p->restore(state_of(load_configuration(files.original)), chunk(world)) ==
                  LV2_STATE_SUCCESS,
              label + "restored");
        p->activate();
        play_constant(*p, 1024);
        p->scheduling_fails = !no_worker;
        p->set_filter(files.b.string());
        const auto out = play_constant(*p, 4096);
        check(std::all_of(out.begin(), out.end(), [](float v) { return near(v, .5f); }),
              label + "the working filter keeps playing");
        check(p->status == as_float(Status::load_failed) &&
                  !decode_host_state(p->save().bytes).failed,
              label + "status load failed; the working filter is saved");
    }
    // A refusal after a worker load has published its filter, before audio
    // has heard it: the accepted load plays and is saved.
    {
        const std::string label = "refusal while the first file is published: ";
        auto p = worker_instance(world, Worker::threaded);
        p->activate();
        play_constant(*p, 1024);
        // A has passed its last check; it publishes on resume.
        hold_at(*p, lv2::WorkerPoint::checked, files.a);
        p->resume();
        p->wait_for_worker(); // Published, not yet heard.
        p->scheduling_fails = true;
        p->set_filter(files.b.string());
        p->run_empty();
        p->scheduling_fails = false;
        settle(*p);
        check(
            near(play_constant(*p, 4096).back(), .25f) &&
                same(decode_host_state(p->save().bytes).configuration, load_configuration(files.a)),
            label + "A plays and is saved");
    }
    // A refusal while a first filter loaded by the worker plays: it keeps
    // playing. This checks that the worker clears `unfiltered` before it
    // publishes (found by mutation in the independent review of PR #55).
    {
        const std::string label = "refusal after a worker-loaded first file: ";
        auto p = worker_instance(world, Worker::threaded);
        p->activate();
        play_constant(*p, 1024);
        p->set_filter(files.a.string());
        settle(*p);
        play_constant(*p, 1024);
        p->scheduling_fails = true;
        p->set_filter(files.b.string());
        const auto out = play_constant(*p, 4096);
        check(std::all_of(out.begin(), out.end(), [](float v) { return near(v, .25f); }),
              label + "A keeps playing");
        check(
            p->status == as_float(Status::load_failed) &&
                same(decode_host_state(p->save().bytes).configuration, load_configuration(files.a)),
            label + "status load failed; A is saved");
    }
}

// EDGE-1 (jrp, 7 December 2026): state holding a list kept whole restores,
// plays the entry that suits the instance and is saved again whole; a list
// with no entry for it is kept too (jrp, 7 December 2026), silent, recorded
// as a list's mismatch, and saved.
void restored_list(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    const auto entry = [](std::uint32_t position, std::string label, Configuration c) {
        return HostListEntry{position, false, false, std::move(label),
                             std::make_shared<const Configuration>(std::move(c))};
    };
    // The list a saved state holds, alone, to compare.
    const auto list_of = [](const HostState& saved) {
        HostState s;
        s.list = saved.list;
        return s.list ? encode_host_state(s) : std::vector<std::byte>{};
    };
    HostState state;
    state.list = std::make_shared<const HostList>(
        HostList{entry(1, "44100.cfg", load_configuration(files.wrong_rate)),
                 entry(2, "b.cfg", load_configuration(files.b))});
    auto p = worker_instance(world, host::Worker::none);
    check(p->restore(encode_host_state(state), chunk(world)) == LV2_STATE_SUCCESS,
          "a list kept whole: restores");
    p->activate();
    check(near(play_constant(*p, 4096).back(), .75f) && !p->failure() &&
              status_of(*p) == as_float(lv2::Status::running),
          "a list kept whole: the entry for 48000 Hz plays");
    check(list_of(decode_host_state(p->save().bytes)) == encode_host_state(state),
          "a list kept whole: saved again whole");
    HostState other;
    other.list = std::make_shared<const HostList>(
        HostList{entry(1, "44100.cfg", load_configuration(files.wrong_rate)),
                 entry(3, "44100-again.cfg", load_configuration(files.wrong_rate))});
    auto q = worker_instance(world, host::Worker::none);
    check(q->restore(encode_host_state(other), chunk(world)) == LV2_STATE_SUCCESS,
          "a list with no entry for the instance: restores");
    q->activate();
    check(q->failure() && q->failure()->list && q->failure()->silent &&
              q->failure()->kind == HostFailureKind::sample_rate &&
              status_of(*q) == as_float(lv2::Status::mismatch) && silent(play_constant(*q, 1024)) &&
              list_of(decode_host_state(q->save().bytes)) == encode_host_state(other),
          "a list with no entry for the instance: kept, silent, and saved");
}

// LV2-12: the status port shows Mismatch for a filter kept although it does
// not suit the instance: after a restart too, and before Audio fault, as the
// log says. A request refused meanwhile shows Load failed, and a filter that
// suits clears both.
void mismatch_status(host::World& world, const fs::path& work) {
    using lv2::Status;
    const auto files = worker_files(work);
    HostState state;
    state.configuration = load_configuration(files.wrong_rate);
    auto p = worker_instance(world, host::Worker::threaded);
    p->activate();
    check(status_of(*p) == as_float(Status::no_filter), "mismatch: No filter first");
    check(p->restore(encode_host_state(state), chunk(world)) == LV2_STATE_SUCCESS &&
              status_of(*p) == as_float(Status::mismatch) && silent(play_constant(*p, 1024)),
          "mismatch: a filter for another rate restored while active is kept, silent");
    p->deactivate();
    p->activate();
    check(status_of(*p) == as_float(Status::mismatch) && silent(play_constant(*p, 1024)),
          "mismatch: shown again after a restart");
    p->log.messages.clear();
    std::vector<float> invalid(2 * 256);
    invalid[0] = std::numeric_limits<float>::quiet_NaN();
    static_cast<void>(render(*p, invalid, 256, 256));
    settle(*p);
    check(p->status == as_float(Status::mismatch) &&
              p->log.contains(LV2_LOG__Error, "The status shows Mismatch instead of Audio fault"),
          "mismatch: shown before Audio fault, as the log says");
    p->set_filter(files.missing.string());
    settle(*p);
    check(p->status == as_float(Status::load_failed) && silent(play_constant(*p, 1024)) &&
              same(decode_host_state(p->save().bytes).configuration, *state.configuration),
          "mismatch: a refused file shows Load failed; the kept filter is still saved");
    p->set_filter(files.a.string());
    settle(*p);
    check(near(play_constant(*p, 4096).back(), .25f) && p->status == as_float(Status::running),
          "mismatch: a filter that suits plays and shows Active");
}

// PLUG-53 (jrp, 26 November 2026: one shared field): a restored state's
// preset name is saved again with its filter, also after a restart, and a
// filter file chosen afterwards saves none.
void preset_name_state(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    auto p = worker_instance(world, host::Worker::threaded);
    HostState state;
    state.configuration = load_configuration(files.original);
    state.preset_name = "Stereo echo";
    check(p->restore(encode_host_state(state), chunk(world)) == LV2_STATE_SUCCESS,
          "preset name: a named state is restored");
    check(decode_host_state(p->save().bytes).preset_name == "Stereo echo",
          "preset name: saved again with its filter");
    p->activate();
    play_constant(*p, 1024);
    p->deactivate();
    p->activate();
    check(decode_host_state(p->save().bytes).preset_name == "Stereo echo",
          "preset name: kept after a restart");
    p->set_filter(files.a.string());
    settle(*p);
    const auto chosen = decode_host_state(p->save().bytes);
    check(near(play_constant(*p, 4096).back(), .25f) &&
              same(chosen.configuration, load_configuration(files.a)) && chosen.preset_name.empty(),
          "preset name: a file chosen afterwards plays and saves no name");
}

// EDGE-4: a session keeps two filters, in state version 7, with no path beside
// them, in an instance that is new and in one that plays. A file chosen while
// there are two takes the place of the one that plays, and the other stays.
void pair_state(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    const auto last = [](host::Plugin& p) { return play_constant(p, 8192).back(); };
    const auto level = [](float gain) {
        return std::make_shared<const Configuration>(Configuration{
            48000, 2, 2, 0, {}, {}, {{{gain}, {{0, 1}}, {{0, 1}}}, {{gain}, {{1, 1}}, {{1, 1}}}}});
    };
    HostBank bank;
    bank.playing = 0;
    bank.partner = 1;
    bank.match_levels = true;
    bank.slots.resize(2);
    bank.slots[1].letter = 1;
    bank.slots[0].filter = level(1);
    bank.slots[1].filter = level(-.25f);
    const auto encoded = [&] {
        HostState s;
        s.bank = std::make_shared<const HostBank>(bank);
        return encode_host_state(s);
    };
    auto fresh = worker_instance(world, host::Worker::threaded);
    check(fresh->restore(encoded(), chunk(world)) == LV2_STATE_SUCCESS, "pair: restored");
    fresh->activate();
    auto p = with_file(world, host::Worker::threaded, files.a);
    last(*p);
    check(p->restore(encoded(), chunk(world)) == LV2_STATE_SUCCESS, "pair: restored while playing");
    for (auto* plugin : {fresh.get(), p.get()}) {
        check(near(last(*plugin), .25f), "pair: the louder is matched to the quieter");
        const auto saved = plugin->save();
        const auto kept = decode_host_state(saved.bytes);
        check(std::to_integer<int>(saved.bytes.at(4)) == 7 && !saved.filter && kept.bank &&
                  kept.bank->slots.size() == 2 && kept.bank->playing == 0,
              "pair: both are saved, with no path");
        std::swap(bank.playing, *bank.partner);
        check(plugin->restore(encoded(), chunk(world)) == LV2_STATE_SUCCESS &&
                  near(last(*plugin), -.25f),
              "pair: restored with the other playing");
        std::swap(bank.playing, *bank.partner);
    }
    p->set_filter(files.a.string());
    settle(*p);
    last(*p);
    const auto saved = p->save();
    const auto kept = decode_host_state(saved.bytes);
    check(kept.bank && !saved.filter && kept.bank->playing == 1 && kept.bank->partner == 0u &&
              same_configuration(*kept.bank->slots[0].filter, *level(1)) &&
              same_configuration(*kept.bank->slots[1].filter, load_configuration(files.a)) &&
              kept.bank->slots[1].source == files.a.filename().string(),
          "pair: a file chosen takes the place of the one that plays");
    // One filter alone again, whose file's path is saved.
    check(p->restore(state_of(load_configuration(files.b)), chunk(world)) == LV2_STATE_SUCCESS &&
              !decode_host_state(p->save().bytes).bank,
          "pair: one filter restored after it");
}

// EDGE-4: filter_slot. At 0, "As saved", the filter the state says plays; from 1,
// that slot, whatever was saved, from the start of the run() that brings it.
void filter_slot(host::World& world) {
    HostBank bank;
    bank.playing = 0;
    bank.partner = 1;
    for (const float gain : {.5f, .25f, 1.f}) {
        HostSlot s;
        s.letter = static_cast<std::uint32_t>(bank.slots.size());
        s.filter = std::make_shared<const Configuration>(Configuration{
            48000, 2, 2, 0, {}, {}, {{{gain}, {{0, 1}}, {{0, 1}}}, {{gain}, {{1, 1}}, {{1, 1}}}}});
        bank.slots.push_back(std::move(s));
    }
    const auto encoded = [&](std::uint32_t playing) {
        bank.playing = playing;
        bank.partner = playing ? 0 : 1;
        HostState s;
        s.bank = std::make_shared<const HostBank>(bank);
        return encode_host_state(s);
    };
    const auto saved = [](host::Plugin& p) {
        return decode_host_state(p.save().bytes).bank->playing;
    };
    const auto p = worker_instance(world, host::Worker::threaded);
    check(p->restore(encoded(0), chunk(world)) == LV2_STATE_SUCCESS, "slot: restored");
    p->activate();
    const auto last = [&] { return play_constant(*p, 2048).back(); };
    check(near(last(), .5f), "slot: as saved, with nothing connected");
    p->connect_slot(true);
    check(near(last(), .5f) && saved(*p) == 0, "slot: as saved");
    p->filter_slot = 3;
    const auto change = play_constant(*p, 512);
    const auto one = change.size() / 512; // Samples a frame.
    check(change[0] > .5f && change[0] < .503f && near(change[255 * one], 1),
          "slot: one crossfade from the first frame: " + std::to_string(change[0]) + ", " +
              std::to_string(change[255 * one]));
    check(near(last(), 1) && saved(*p) == 2, "slot: C plays and is saved");
    p->filter_slot = 7;
    check(near(last(), 1) && saved(*p) == 2, "slot: an empty slot leaves what plays");
    p->filter_slot = 2;
    check(near(last(), .25f) && saved(*p) == 1, "slot: B after an empty slot");
    // The port is a level: a session restored under it plays its slot.
    check(p->restore(encoded(2), chunk(world)) == LV2_STATE_SUCCESS && near(last(), .25f),
          "slot: the port decides over the state");
    p->filter_slot = 0;
    check(near(last(), .25f), "slot: As saved changes nothing by itself");
    check(p->restore(encoded(2), chunk(world)) == LV2_STATE_SUCCESS && near(last(), 1),
          "slot: As saved, and the state decides");
    for (const float odd : {-1.f, std::numeric_limits<float>::quiet_NaN()}) {
        p->filter_slot = odd;
        check(near(last(), 1), "slot: not a slot");
    }
    p->filter_slot = 1e9f; // The last slot, empty.
    check(near(last(), 1), "slot: far past the last");
    // Before the first run(), and across a restart.
    p->filter_slot = 1;
    p->deactivate();
    p->activate();
    check(near(play_constant(*p, 1024).back(), .5f) && saved(*p) == 0, "slot: after a restart");
    // Restored while it does not run, with the port at As saved again: what the
    // port said before chooses nothing.
    p->filter_slot = 2;
    check(near(last(), .25f), "slot: B before it stops");
    p->deactivate();
    p->filter_slot = 0;
    check(p->restore(encoded(2), chunk(world)) == LV2_STATE_SUCCESS && saved(*p) == 2,
          "slot: restored while stopped, and saved");
    p->activate();
    check(near(play_constant(*p, 1024).back(), 1) && saved(*p) == 2,
          "slot: what it asked for before it stopped plays");
    p->connect_slot(false);
    check(near(last(), 1), "slot: unconnected again");
}

// EDGE-20: a session keeps the speaker settings and "Never play unfiltered
// sound" in its state (version 7). No file path is saved beside them: an
// earlier Convolver refuses the state and would play the file without its
// mutes. A state without them leaves the instance's alone.
void output_settings_state(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    const auto last = [](host::Plugin& p) {
        const auto out = render(p, std::vector<float>(8192 * 2, 1.f), 8192, 256);
        return std::pair{out[out.size() - 2], out.back()};
    };
    auto p = with_file(world, host::Worker::threaded, files.a);
    check(!saved_path(*p).empty(), "output settings: a chosen file's path is saved");
    const auto [left, right] = last(*p);
    check(left != 0 && right != 0, "output settings: the filter plays on both outputs");
    auto state = decode_host_state(p->save().bytes);
    state.outputs = {{"Woofer", -20, 0, true, false}, {"Tweeter", 0, 0, false, true}};
    check(p->restore(encode_host_state(state), chunk(world)) == LV2_STATE_SUCCESS,
          "output settings: restored");
    const auto set = last(*p);
    check(near(set.first, left * -.1f) && set.second == 0,
          "output settings: trimmed, inverted and muted");
    // The same file chosen again: its path is known, and still not saved.
    p->set_filter(files.a.string());
    settle(*p);
    const auto saved = p->save();
    const auto kept = decode_host_state(saved.bytes);
    check(kept.outputs == state.outputs && std::to_integer<int>(saved.bytes.at(4)) == 7,
          "output settings: a chosen file keeps them, saved in version 7");
    check(reported(*p) == files.a.string() && !saved.filter,
          "output settings: no path is saved beside them");
    auto reopened = worker_instance(world, host::Worker::threaded);
    check(reopened->restore(saved.bytes, chunk(world)) == LV2_STATE_SUCCESS,
          "output settings: reopened");
    reopened->activate();
    const auto again = last(*reopened);
    check(near(again.first, left * -.1f) && again.second == 0,
          "output settings: played by the reopened session");
    check(p->restore(state_of(load_configuration(files.b)), chunk(world)) == LV2_STATE_SUCCESS &&
              decode_host_state(p->save().bytes).outputs == state.outputs,
          "output settings: a state without them leaves them alone");
    // A host cannot be told of the neutral settings an aligned copy goes with,
    // so it is refused beside the ones it was made from, not aligned twice.
    const auto copy = work / "worker" / "aligned.cfg";
    write_text(copy,
               "48000 2 2 0\n0 0\n0 0\nimpulse.wav\n0\n0.75\n-0.1\nimpulse.wav\n0\n1.75\n1\n");
    state.outputs = {{"", -20, 0, true, false}, {}};
    check(p->restore(encode_host_state(state), chunk(world)) == LV2_STATE_SUCCESS,
          "aligned copy: restored");
    p->set_filter(files.b.string());
    settle(*p);
    const auto original = last(*p);
    p->set_filter(copy.string());
    settle(*p);
    check(reported(*p) == files.b.string() && last(*p) == original && p->failure(),
          "aligned copy: taken beside the settings it holds");
    auto fresh = with_file(world, host::Worker::threaded, copy);
    const auto alone = last(*fresh);
    check(near(alone.first, original.first) && near(alone.second, original.second),
          "aligned copy: a new instance plays it at another level");
    // "Never play unfiltered sound", in a session with no filter.
    HostState box;
    box.never_unfiltered = true;
    auto empty = worker_instance(world, host::Worker::threaded);
    check(empty->restore(encode_host_state(box), chunk(world)) == LV2_STATE_SUCCESS,
          "output settings: the box alone is restored");
    empty->activate();
    const auto silent = play_constant(*empty, 1024);
    check(std::all_of(silent.begin(), silent.end(), [](float v) { return v == 0; }) &&
              decode_host_state(empty->save().bytes).never_unfiltered == true,
          "output settings: an empty instance under the box plays its input, or loses the box");
}

// PLUG-23: the discrete-6-6 plug-in takes a 2-in, 6-out filter, as REAPER
// gives VST3 plug-ins on a six-channel track. It reads inputs 1-2: its output
// matches discrete-2-6's exactly whatever plays on inputs 3-6; bypass plays
// silence (the filter's counts differ); the saved filter keeps its own two
// inputs and plays the same once restored on six again. Then, bypassed,
// replacements between filters with and without a dry signal fade, never jump.
void wider_inputs(host::World& world, const Fixture& f) {
    const std::string label = "a 2-in, 6-out filter on discrete-6-6: ";
    const auto rate = f.filter.sample_rate;
    host::Plugin wide(world, world.plugin(6, 6), rate);
    auto narrow = instance(world, f.filter);
    check(wide.instantiated(), label + "instantiates");
    check(wide.restore(state_of(f.filter), chunk(world)) == LV2_STATE_SUCCESS &&
              narrow->restore(state_of(f.filter), chunk(world)) == LV2_STATE_SUCCESS,
          label + "restored");
    wide.activate();
    narrow->activate();
    const std::size_t frames = 4096;
    std::vector<float> two(frames * 2), six(frames * 6);
    std::uint32_t seed = 23;
    for (std::size_t t = 0; t < frames; ++t)
        for (std::size_t c = 0; c < 6; ++c) {
            seed = seed * 1664525U + 1013904223U;
            const float noise = static_cast<float>(seed >> 8) / 16777216.f - .5f;
            const float v = c < 2 && t * 2 + c < f.input.size() ? f.input[t * 2 + c] : noise;
            six[t * 6 + c] = v;
            if (c < 2)
                two[t * 2 + c] = v;
        }
    const auto a = render(wide, six, frames, 256), b = render(*narrow, two, frames, 256);
    // Exact although both live at once (PERF-55): at Latency 0 the filter is too
    // short to use a block larger than the first, so neither is staggered.
    check(a == b, label + "inputs 3-6 changed the output");
    check(std::any_of(a.begin(), a.end(), [](float v) { return v != 0; }), label + "plays nothing");
    wide.enabled = 0;
    const auto bypassed = render(wide, six, frames, 256);
    check(std::all_of(bypassed.begin() + 6 * 256, bypassed.end(), [](float v) { return v == 0; }),
          label + "bypass is not silent");
    wide.enabled = 1;
    const auto saved = wide.save();
    const auto kept = decode_host_state(saved.bytes).configuration;
    check(kept && kept->input_channels == 2 && same(kept, f.filter),
          label + "saved with other channel counts than the filter's");
    host::Plugin reopened(world, world.plugin(6, 6), rate);
    check(reopened.restore(saved.bytes, chunk(world)) == LV2_STATE_SUCCESS,
          label + "reopened on six inputs");
    reopened.activate();
    auto fresh = instance(world, f.filter);
    check(fresh->restore(state_of(f.filter), chunk(world)) == LV2_STATE_SUCCESS, label + "fresh");
    fresh->activate();
    check(render(reopened, six, frames, 256) == render(*fresh, two, frames, 256),
          label + "the reopened filter sounds different");

    // Bypassed, constant input 1: identity (the empty instance), the
    // crossover, a 6x6 filter, the crossover. The 5.33 ms crossfade moves at
    // most 1/crossfade a frame; each ends silent (crossover) or at the input.
    host::Plugin p(world, world.plugin(6, 6), rate);
    p.activate();
    p.enabled = 0;
    const std::vector<float> ones(4096 * 6, 1.f);
    auto out = render(p, ones, 4096, 256);
    float previous = out[(4096 - 1) * 6];
    check(previous == 1, label + "bypass on an empty instance does not pass the input");
    auto equal = unfiltered_configuration({rate, 6, 6}, false);
    for (auto& path : equal.paths)
        for (auto& v : path.impulse)
            v *= .5f;
    for (const auto& [next, want, what] :
         {std::tuple{f.filter, 0.f, "identity to the crossover"},
          std::tuple{equal, 1.f, "the crossover to a 6x6 filter"},
          std::tuple{f.filter, 0.f, "a 6x6 filter to the crossover"}}) {
        check(p.restore(state_of(next), chunk(world)) == LV2_STATE_SUCCESS,
              label + what + ": restored");
        out = render(p, ones, 4096, 256);
        float step = 0;
        for (std::size_t t = 0; t < 4096; ++t)
            for (std::size_t c = 0; c < 6; ++c) {
                const float v = out[t * 6 + c];
                step = std::max(step, std::abs(v - (t ? out[(t - 1) * 6 + c] : previous)));
            }
        previous = out[(4096 - 1) * 6];
        check(step <= 1.f / 200, label + what + ": the bypassed output jumped by " +
                                     std::to_string(step) + " in one frame");
        check(std::all_of(out.end() - 6, out.end(), [&](float v) { return v == want; }),
              label + what + ": does not end at " + std::to_string(want));
    }
}

// LV2 state, restore(): "The plugin MUST gracefully fall back to a default
// value when a value can not be retrieved. This allows the host to reset the
// plugin state with an empty map." The default is an empty instance: identity
// for equal counts, no failure, no path, and loads still outstanding lose.
void empty_state_resets(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    using host::Worker;
    using lv2::Status;
    const auto is_empty_instance = [&](host::Plugin& p, const std::string& label) {
        const auto s = decode_host_state(p.save().bytes);
        check(!s.configuration && !s.failed, label + "saved as an empty instance");
        check(saved_path(p).empty() && reported(p).empty(), label + "no path saved or reported");
        check(!p.failure() && status_of(p) == as_float(Status::no_filter),
              label + "no failure, status no filter");
        check(near(play_constant(p, 4096).back(), 1.f), label + "plays identity");
    };
    {
        // jrp's reproduction: a gain-of-two filter, then an empty map.
        const std::string label = "empty map over a filter: ";
        auto p = worker_instance(world, Worker::threaded);
        auto gain_two = load_configuration(files.original);
        for (auto& path : gain_two.paths)
            for (auto& v : path.impulse)
                v *= 4; // .5 to 2.
        check(p->restore(state_of(gain_two), chunk(world)) == LV2_STATE_SUCCESS,
              label + "restored");
        p->activate();
        check(near(play_constant(*p, 2048).back(), 2.f), label + "gain two plays");
        check(p->restore_empty() == LV2_STATE_SUCCESS, label + "empty map accepted");
        is_empty_instance(*p, label);
    }
    {
        const std::string label = "empty map over a file: ";
        auto p = with_file(world, Worker::threaded, files.original);
        check(saved_path(*p) == files.original.string(), label + "file loaded");
        p->notified.clear();
        check(p->restore_empty() == LV2_STATE_SUCCESS, label + "empty map accepted");
        p->run_empty();
        check(!p->notified.empty() && p->notified.front().empty(),
              label + "patch:Set reports that no file plays");
        is_empty_instance(*p, label);
    }
    {
        const std::string label = "empty map after a failed first load: ";
        auto p = with_file(world, Worker::threaded, files.missing);
        check(p->failure() && silent(play_constant(*p, 1024)), label + "failed and silent");
        check(p->restore_empty() == LV2_STATE_SUCCESS, label + "empty map accepted");
        is_empty_instance(*p, label);
    }
    // Loads still outstanding lose to the reset: one whose answer has not
    // arrived, and ones queued or running when restore() is called (restore()
    // waits for work() and is the newer request either way).
    {
        const std::string label = "empty map with an answer outstanding: ";
        auto p = worker_instance(world, Worker::threaded);
        p->activate();
        p->set_filter(files.a.string());
        p->run_empty();
        p->wait_for_worker(); // A is installed; its answer is not yet delivered.
        check(p->restore_empty() == LV2_STATE_SUCCESS, label + "empty map accepted");
        p->run_empty();
        p->run_empty();
        is_empty_instance(*p, label);
    }
    for (int i = 0; i < 4; ++i) {
        const std::string label = "empty map during a load: ";
        auto p = with_file(world, Worker::threaded, files.original);
        p->set_filter(files.a.string());
        p->run_empty();
        check(p->restore_empty() == LV2_STATE_SUCCESS, label + "empty map accepted");
        settle(*p);
        is_empty_instance(*p, label);
    }
    {
        // Unequal counts: an empty instance is silent.
        const std::string label = "empty map, 2 to 6: ";
        const Configuration filter{48000, 2, 6, 0, {}, {}, {{{1}, {{0, 1}}, {{0, 1}}}}};
        auto p = instance(world, filter);
        check(p->restore(state_of(filter), chunk(world)) == LV2_STATE_SUCCESS, label + "restored");
        p->activate();
        check(p->restore_empty() == LV2_STATE_SUCCESS && !p->failure() &&
                  !decode_host_state(p->save().bytes).configuration,
              label + "empty map accepted, nothing saved");
        std::vector<float> ones(4096 * 2, 1.f);
        check(silent(render(*p, ones, 4096, 256)), label + "plays silence");
    }
}

// --- State with a path (LV2-2) ------------------------------------------------------
void path_state(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    const auto folder = files.original.parent_path();
    auto& urids = world.urids();
    const auto filter_key = urids.map(host::filter_uri().c_str());
    const auto state_key = urids.map(host::state_uri().c_str());
    const auto as_bytes = [](const std::string& text, bool nul) {
        std::vector<std::byte> v(text.size() + (nul ? 1 : 0));
        std::memcpy(v.data(), text.data(), text.size());
        return v;
    };
    const auto path_property = [&](const std::string& path, LV2_URID type, bool nul = true) {
        return host::Property{filter_key, type, as_bytes(path, nul),
                              LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE};
    };
    const auto atom_path = urids.map(LV2_ATOM__Path);

    // Saved with state:mapPath: a path inside the state folder is relative,
    // and restoring maps it back.
    {
        auto p = worker_instance(world, host::Worker::synchronous);
        p->set_state_folder(folder);
        p->activate();
        p->set_filter(files.b.string());
        settle(*p);
        const auto saved = p->save();
        check(saved.properties == 2 && saved.filter && saved.filter->type == atom_path &&
                  saved.path() == "b.cfg" && p->paths_freed() > 0,
              "the path is saved mapped (relative to the state folder), freed with freePath");
        auto q = worker_instance(world, host::Worker::synchronous);
        q->set_state_folder(folder);
        check(q->restore(saved.all) == LV2_STATE_SUCCESS, "state with a path restores");
        q->activate();
        const auto level = play_constant(*q, 2048).back();
        const auto path = reported(*q);
        check(near(level, .75f) && path == files.b.string() && saved_path(*q) == "b.cfg",
              "restored: the embedded filter plays and the absolute path is reported (" + path +
                  ", level " + std::to_string(level) + ")");
        // The file changes; the embedded copy still wins.
        auto r = worker_instance(world, host::Worker::synchronous);
        r->set_state_folder(folder);
        auto changed = saved.all;
        for (auto& property : changed)
            if (property.key == filter_key)
                property = path_property("a.cfg", atom_path);
        r->restore(changed);
        r->activate();
        check(near(play_constant(*r, 2048).back(), .75f),
              "the embedded copy is preferred to the file");
    }
    // PERF-26 (jrp's review of 7bd024f): save() encodes and stores outside
    // the lock, from a snapshot taken under it. A restore after the lock is
    // released and before encoding must not reach the saved state: the
    // embedded filter and the path both come from the one moment the
    // snapshot was taken, and the next save has the restored filter and its
    // path. (The settings are ports, which the host saves itself.)
    {
        auto p = with_file(world, host::Worker::synchronous, files.a);
        const auto before = p->save();
        bool restored = false;
        p->during_save = [&] {
            restored =
                p->restore({path_property(files.b.string(), atom_path)}) == LV2_STATE_SUCCESS;
        };
        const auto saved = p->save();
        check(restored && saved.status == LV2_STATE_SUCCESS && saved.properties == 2 &&
                  saved_path(*p) == files.b.string(),
              "a restore during a save lands");
        check(saved.bytes == before.bytes && saved.path() == files.a.string(),
              "a save overlapping a restore keeps its filter and path from one snapshot");
        const auto next = p->save();
        check(next.bytes != before.bytes && next.path() == files.b.string() &&
                  near(play_constant(*p, 2048).back(), .75f),
              "the next save has the restored filter and its path");
    }
    // A path alone, as PipeWire's filter-chain passes it (type 0, no NUL),
    // an atom:String or an atom:Path.
    for (const auto& [name, property] :
         {std::pair{"PipeWire's bare value", path_property(files.a.string(), 0, false)},
          std::pair{"atom:String", path_property(files.a.string(), urids.map(LV2_ATOM__String))},
          std::pair{"atom:Path", path_property(files.a.string(), atom_path)}}) {
        auto p = worker_instance(world, host::Worker::none);
        check(p->restore({property}) == LV2_STATE_SUCCESS,
              std::string(name) + ": a path alone restores");
        p->activate();
        check(near(play_constant(*p, 2048).back(), .25f) &&
                  status_of(*p) == as_float(lv2::Status::running) &&
                  saved_path(*p) == files.a.string(),
              std::string(name) + ": the file plays and is saved");
    }
    // An unusable embedded copy falls back on the file; neither is a failed load.
    {
        const std::vector<std::byte> garbage(40, std::byte{0x5a});
        auto p = worker_instance(world, host::Worker::none);
        check(p->restore({host::Property{state_key, chunk(world), garbage, 0},
                          path_property(files.a.string(), atom_path)}) == LV2_STATE_SUCCESS,
              "a damaged embedded copy falls back on the file");
        p->activate();
        check(near(play_constant(*p, 2048).back(), .25f) && !p->failure() &&
                  p->log.contains(LV2_LOG__Error, "could not be read"),
              "the file plays; the damaged copy was explained");
        auto q = worker_instance(world, host::Worker::none);
        check(q->restore({host::Property{state_key, chunk(world), garbage, 0},
                          path_property(files.missing.string(), atom_path)}) != LV2_STATE_SUCCESS,
              "neither copy usable: restore fails");
        q->activate();
        check(status_of(*q) == as_float(lv2::Status::load_failed) && q->failure() &&
                  q->failure()->kind == HostFailureKind::filter_file && q->failure()->silent &&
                  silent(play_constant(*q, 1024)),
              "neither copy usable: a failed first load, silent");
        // PLUG-84 (jrp, 7 December 2026): restored state is kept, silent,
        // when it only does not suit the instance's rate or ports.
        check(q->restore({path_property(files.wrong_rate.string(), atom_path)}) ==
                      LV2_STATE_SUCCESS &&
                  q->failure() && q->failure()->kind == HostFailureKind::sample_rate &&
                  q->failure()->silent && saved_path(*q) == files.wrong_rate.string() &&
                  silent(play_constant(*q, 1024)),
              "a saved path to a filter for another rate is kept, silent, and recorded as such");
    }
    // EDGE-8: a list shared with the command line can reference an
    // uninstalled IR in an entry wider than every LV2 layout (since LV2-16,
    // wider than every plug-in). Neither LV2 load path needs it.
    {
        const auto list = folder / "mixed-widths.txt";
        const auto wide = static_cast<std::size_t>(identity::max_fixed_channels) + 1;
        std::string delays;
        for (std::size_t i = 0; i < wide; ++i)
            delays += i ? " 0" : "0";
        write_text(folder / "wide.cfg", "48000 2 " + std::to_string(wide) + " 0\n0 0\n" + delays +
                                            "\nabsent.wav\n0\n1\n" + std::to_string(wide - 1) +
                                            "\n");
        write_text(list, "a.cfg\nwide.cfg\n");
        auto restored = worker_instance(world, host::Worker::none);
        check(restored->restore({path_property(list.string(), atom_path)}) == LV2_STATE_SUCCESS,
              "restore a list with an unreachable entry wider than every layout");
        restored->activate();
        auto chosen = with_file(world, host::Worker::threaded, list);
        for (auto* plugin : {restored.get(), chosen.get()})
            check(near(play_constant(*plugin, 2048).back(), .25f) &&
                      same(decode_host_state(plugin->save().bytes).configuration,
                           load_configuration(files.a)),
                  "LV2 must play and save only the stereo entry");
    }
    // PLUG-84: an embedded copy for another rate gives way to the saved
    // file when the file (a list) has an entry that suits; otherwise the copy
    // is kept, explained once, and saved.
    {
        const Configuration other_rate{44100, 2, 2, 0, {}, {}, {{{.5f}, {{0, 1}}, {{0, 1}}}}};
        const auto copy = host::Property{state_key, chunk(world), state_of(other_rate), 0};
        const auto list = folder / "rates.txt";
        write_text(list, "44100.cfg\na.cfg\n");
        auto p = worker_instance(world, host::Worker::none);
        check(p->restore({copy, path_property(list.string(), atom_path)}) == LV2_STATE_SUCCESS,
              "a copy for another rate with a list: restores");
        p->activate();
        check(near(play_constant(*p, 2048).back(), .25f) && !p->failure() &&
                  status_of(*p) == as_float(lv2::Status::running),
              "a copy for another rate with a list: the list's entry for 48000 Hz plays");
        auto q = worker_instance(world, host::Worker::none);
        check(q->restore({copy, path_property(files.wrong_rate.string(), atom_path)}) ==
                  LV2_STATE_SUCCESS,
              "a copy and a file both for another rate: restores");
        q->activate();
        check(q->failure() && q->failure()->kind == HostFailureKind::sample_rate &&
                  q->failure()->silent && status_of(*q) == as_float(lv2::Status::mismatch) &&
                  silent(play_constant(*q, 1024)) &&
                  same(decode_host_state(q->save().bytes).configuration, other_rate),
              "a copy and a file both for another rate: the copy is kept, silent, and saved");
        check(q->log.contains(LV2_LOG__Error, "saves it with the session") &&
                  !q->log.contains(LV2_LOG__Error, "Not loaded"),
              "a copy and a file both for another rate: explained once, as kept");
    }
    // lilv saves the path in its own state files and maps it back.
    {
        auto p = with_file(world, host::Worker::synchronous, files.b);
        // As Jalv does: scratch, copy, link and save folders, so lilv links
        // to the file from the saved state.
        const auto save_dir = fs::absolute(work / "lilv-state");
        const auto scratch = fs::absolute(work / "lilv-scratch");
        for (const auto& d : {save_dir, scratch}) {
            fs::remove_all(d);
            fs::create_directories(d);
        }
        const auto get_port = [](const char*, void*, std::uint32_t*,
                                 std::uint32_t*) -> const void* { return nullptr; };
        LilvState* state = lilv_state_new_from_instance(
            p->plugin(), p->instance(), urids.map_feature(), scratch.c_str(), save_dir.c_str(),
            save_dir.c_str(), save_dir.c_str(), get_port, nullptr,
            LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE, nullptr);
        check(state != nullptr, "lilv saves an instance with a path");
        if (state) {
            check(lilv_state_save(world.get(), urids.map_feature(), urids.unmap_feature(), state,
                                  "urn:convolver:test-path-state", save_dir.c_str(),
                                  "state.ttl") == 0,
                  "lilv writes the state with a path");
            lilv_state_free(state);
            LilvNode* subject = lilv_new_uri(world.get(), "urn:convolver:test-path-state");
            LilvState* reread = lilv_state_new_from_file(world.get(), urids.map_feature(), subject,
                                                         (save_dir / "state.ttl").c_str());
            lilv_node_free(subject);
            check(reread != nullptr, "lilv reads the state with a path");
            if (reread) {
                auto q = worker_instance(world, host::Worker::synchronous);
                lilv_state_restore(reread, q->instance(), nullptr, nullptr, 0, nullptr);
                lilv_state_free(reread);
                q->activate();
                const auto path = saved_path(*q);
                check(near(play_constant(*q, 2048).back(), .75f) && !path.empty() &&
                          fs::equivalent(path, files.b),
                      "lilv's state restores the filter and its path (" + path + ")");
            }
        }
    }
}
} // namespace

// --- Settings (LV2-7) ----------------------------------------------------------------
// The Gain, Mix and Latency ports, with the scaling filters above (the
// original plays the input at 0.5, B at 0.75) and a constant input of 1.
bool close_to(float actual, double expected) {
    return std::abs(actual - expected) <= 1e-4 * std::max(1.0, std::abs(expected));
}
void settings_ports(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    const auto original = files.original.string(), b = files.b.string();
    using host::Worker;
    const auto from_db = [](double db) { return std::pow(10.0, db / 20); };
    {
        auto p = with_file(world, Worker::threaded, original);
        check(close_to(play_constant(*p, 4096).back(), .5),
              "settings: the defaults play as before");
        // PLUG-10: the meter ports follow what the outputs play.
        check(std::abs(p->output_peak - 20 * std::log10(.5f)) < .01f && p->overs == 0,
              "meters: the output peak " + std::to_string(p->output_peak) + " dBFS, " +
                  std::to_string(p->overs) + " over full scale");
        p->gain = -6;
        check(close_to(play_constant(*p, 4096).back(), .5 * from_db(-6)),
              "settings: Gain -6 dB scales the filtered signal");
        p->gain = 1000;
        check(close_to(play_constant(*p, 4096).back(), .5 * from_db(max_gain_db)),
              "settings: Gain above its range plays at " + std::to_string(max_gain_db) + " dB");
        check(p->output_peak > 17.9f && p->overs > 0,
              "meters: a loud output's peak " + std::to_string(p->output_peak) + " dBFS, " +
                  std::to_string(p->overs) + " over full scale");
        // A host that leaves the optional meters unconnected: the audio
        // plays as before and nothing is written to them.
        p->connect_meters(false);
        p->output_peak = 1;
        p->overs = -1;
        check(close_to(play_constant(*p, 4096).back(), .5 * from_db(max_gain_db)) &&
                  p->output_peak == 1 && p->overs == -1,
              "meters: unconnected meter ports written or the audio changed");
        p->connect_meters(true);
        p->gain = 0;
        p->mix = 0;
        check(close_to(play_constant(*p, 4096).back(), 1), "settings: Mix 0% plays the input");
        p->mix = 50;
        check(close_to(play_constant(*p, 4096).back(), .75),
              "settings: Mix 50% plays half of each");
        p->gain = -6;
        check(close_to(play_constant(*p, 4096).back(), .5 + .25 * from_db(-6)),
              "settings: Gain leaves Mix's dry share alone");
        p->gain = 0;
        p->mix = 100;
        check(p->latency == 0, "settings: Latency 0 reports 0 frames");

        // A new Latency while active: the worker builds the processor, the
        // latency port reports it once it plays, and the audio has it.
        p->latency_frames = 256;
        settle(*p);
        check(p->latency == 256, "settings: Latency 256 is reported once it plays");
        check(p->log.contains(LV2_LOG__Note, "Latency changed from 0 to 256 frames"),
              "settings: the log says the Latency changed");
        auto out = play_constant(*p, 1024);
        check(close_to(out[255], 0) && close_to(out[256], .5) && close_to(out.back(), .5),
              "settings: after Latency 256 the audio is delayed by 256 frames");
        // A new filter plays at the new Latency.
        p->set_filter(b);
        settle(*p);
        check(p->latency == 256 && close_to(play_constant(*p, 4096).back(), .75),
              "settings: a filter loaded after a Latency change plays at it");
        // Values between the choices count as the nearest; rapid changes
        // end at the last one.
        p->latency_frames = 300;
        settle(*p);
        check(p->latency == 256, "settings: Latency 300 counts as 256");
        for (const float frames : {64.f, 128.f, 2000.f}) {
            p->latency_frames = frames;
            p->run_empty();
        }
        // The worker may build a value it read before the last change; the
        // last one is then asked for once that request has finished.
        settle(*p);
        settle(*p);
        check(p->latency == 2048 && close_to(play_constant(*p, 8192).back(), .75),
              "settings: after rapid Latency changes the last one (2000, so 2048) plays");
        // Deactivated and activated again: the chosen settings stay.
        p->gain = -6;
        p->deactivate();
        p->activate();
        p->run_empty();
        check(p->latency == 2048 && close_to(play_constant(*p, 8192).back(), .75 * from_db(-6)),
              "settings: reactivation keeps Gain and Latency");
    }
    // PLUG-10: the Gain mode. The filter is one tap of 0.5, so both
    // Clip-safe and Estimated play it at 6 dB, and a constant input of 1
    // comes out at 1; the Gain setting is kept for Set.
    {
        auto p = worker_instance(world, Worker::threaded);
        p->gain = -6;
        p->gain_mode = 2;
        p->activate();
        p->set_filter(original);
        settle(*p);
        check(close_to(play_constant(*p, 4096).back(), 1),
              "settings: Clip-safe plays the filter's figure");
        p->gain_mode = 1;
        settle(*p);
        check(close_to(play_constant(*p, 4096).back(), 1),
              "settings: Estimated plays the filter's figure");
        check(p->log.contains(LV2_LOG__Note, "Gain mode set to Estimated: gain 6 dB (Estimated)."),
              "settings: the log says the Gain mode changed");
        p->gain_mode = 0;
        settle(*p);
        check(close_to(play_constant(*p, 4096).back(), .5 * from_db(-6)),
              "settings: Set plays the Gain setting again");
        // Any other value counts as the nearest mode.
        p->gain_mode = 7;
        settle(*p);
        check(close_to(play_constant(*p, 4096).back(), 1),
              "settings: a Gain mode above the last counts as Clip-safe");
        // Chosen while inactive: the activation finds Estimated's figure.
        p->deactivate();
        p->gain_mode = 1;
        p->activate();
        check(close_to(play_constant(*p, 4096).back(), 1),
              "settings: Estimated chosen while inactive plays from the activation");
        // A filter loaded in Estimated plays at its own figure.
        p->set_filter(b);
        settle(*p);
        check(close_to(play_constant(*p, 4096).back(), 1),
              "settings: a filter loaded in Estimated plays at its own figure");
    }
    // Free-wheeling (work() inside run()): the new Latency plays from the next call.
    {
        auto p = with_file(world, Worker::synchronous, original);
        p->latency_frames = 128;
        p->run_empty();
        p->run_empty();
        check(p->latency == 128, "settings: free-wheeling, Latency 128 plays from the next call");
    }
    // Without a worker: a new Latency waits for the next activation; one
    // chosen before activation plays from the start.
    {
        auto p = worker_instance(world, Worker::none);
        p->latency_frames = 1024;
        p->activate();
        p->run_empty();
        check(p->latency == 1024, "settings: a Latency chosen before activation plays from it");
        p->latency_frames = 512;
        p->run_empty();
        p->run_empty();
        check(p->latency == 1024, "settings: without a worker, a new Latency waits");
        p->deactivate();
        p->activate();
        p->run_empty();
        check(p->latency == 512, "settings: without a worker, the next activation applies it");
    }
    // A first load refused (the worker queue full) while the worker builds a
    // new Latency: the processor it built stays silent too, as nothing is
    // installed.
    {
        auto p = worker_instance(world, Worker::threaded);
        p->activate();
        p->run_empty();
        p->pause_at(lv2::WorkerPoint::latency_built);
        p->latency_frames = 256;
        p->run_empty();
        p->wait_until_paused();
        p->schedules_to_fail = 1;
        p->set_filter(original);
        p->run_empty();
        p->resume();
        settle(*p);
        const auto out = play_constant(*p, 2048);
        check(p->latency == 256 && p->status == as_float(lv2::Status::load_failed) &&
                  std::all_of(out.begin(), out.end(), [](float v) { return v == 0.f; }),
              "settings: after a refused first load a new Latency plays silence");
        // Reset by an empty state: plays dry again, at a new Latency too.
        check(p->restore_empty() == LV2_STATE_SUCCESS, "settings: empty restore");
        p->latency_frames = 512;
        settle(*p);
        settle(*p);
        const auto dry = play_constant(*p, 2048);
        check(p->latency == 512 && p->status == as_float(lv2::Status::no_filter) &&
                  close_to(dry[511], 0) && close_to(dry.back(), 1),
              "settings: after an empty restore a new Latency plays dry");
    }
    // A queued Latency request: newer choices wait for it rather than queue
    // their own, and it builds the newest one.
    {
        auto p = worker_instance(world, Worker::deferred);
        p->activate();
        p->run_empty();
        for (const float frames : {64.f, 128.f, 256.f}) {
            p->latency_frames = frames;
            p->run_empty();
        }
        check(p->queued_work() == 1, "settings: Latency changes queue one request at a time");
        p->run_deferred_work();
        p->run_empty();
        check(p->latency == 256, "settings: the queued request builds the newest Latency");
        // Back to a value asked for before the worker read the newer one:
        // the processor it built has the newer one, so it is asked for again.
        p->latency_frames = 512;
        p->run_empty();
        p->latency_frames = 1024;
        p->run_empty();
        p->run_deferred_work();
        p->latency_frames = 512;
        p->run_empty();
        check(p->queued_work() == 1,
              "settings: a Latency asked for before the newer one that was built is asked again");
        p->run_deferred_work();
        p->run_empty();
        check(p->latency == 512, "settings: it plays once the worker has built it");
        // As JUCE's host does: freed with the request still queued, which
        // its worker then runs. cleanup() waits for it, so it finds the
        // instance alive (the sanitizer build would catch a freed one).
        p->latency_frames = 2048;
        p->run_empty();
        check(p->queued_work() == 1 && p->free_before_queued_work() == 0,
              "settings: cleanup() waits for work the host queued before freeing");
    }
    // LV2-9: the same for a Gain mode request, which pluginval's Automation
    // test queues in JUCE's host just before it frees the instance.
    {
        auto p = worker_instance(world, Worker::deferred);
        p->activate();
        p->run_empty();
        p->gain_mode = 1;
        p->run_empty();
        check(p->queued_work() == 1 && p->free_before_queued_work() == 0,
              "settings: cleanup() waits for a Gain mode request the host queued");
    }
}
// EDGE-14, EDGE-26 and EDGE-13: the last three control inputs, on a stereo file
// of one tap of 0.5 on each channel, 100 frames into it (at 40 in the other).
void width_match_and_delay(host::World& world, const fs::path& work) {
    const auto file = [&](const char* name, std::size_t at) {
        const auto path = work / "worker" / name;
        fs::create_directories(path.parent_path());
        fs::remove(path);
        std::vector<float> samples(2 * 101);
        samples[2 * at] = samples[2 * at + 1] = .5f;
        AudioWriter writer(path, {48000, 2}, OutputEncoding{Container::wav, SampleType::float32});
        writer.write(samples);
        writer.close();
        return path;
    };
    const auto at_100 = file("at-100.wav", 100), at_40 = file("at-40.wav", 40);
    // An impulse on the left alone, after silence: the frame it comes out at, and
    // the two channels there.
    struct Heard {
        std::size_t at = 0;
        float left = 0, right = 0;
    };
    const auto probe = [](host::Plugin& p) {
        render(p, {}, 4096, 256);
        const auto out = render(p, {1.f, 0.f}, 1024, 256);
        for (std::size_t t = 0; t < 1024; ++t)
            if (std::abs(out[2 * t]) > 1e-6f || std::abs(out[2 * t + 1]) > 1e-6f)
                return Heard{t, out[2 * t], out[2 * t + 1]};
        return Heard{1024};
    };
    const auto heard = [&](host::Plugin& p, const Heard& expected, const std::string& what) {
        const auto h = probe(p);
        check(h.at == expected.at && close_to(h.left, expected.left) &&
                  close_to(h.right, expected.right),
              "width, match and delay: " + what + " played " + std::to_string(h.left) + ", " +
                  std::to_string(h.right) + " at frame " + std::to_string(h.at));
    };
    auto p = with_file(world, host::Worker::threaded, at_100);
    heard(*p, {100, .5f, 0}, "the defaults");
    p->width = 0;
    heard(*p, {100, .25f, .25f}, "Width 0%");
    p->width = 200;
    heard(*p, {100, .375f, -.125f}, "Width 200%");
    p->width = std::numeric_limits<float>::quiet_NaN();
    heard(*p, {100, .375f, -.125f}, "a Width that is no number, after 200%");
    p->width = 100;
    // One tap of 0.5 on each channel is 6.02 dB quieter than its input.
    p->match_loudness = 1;
    settle(*p);
    heard(*p, {100, 1, 0}, "Match loudness");
    check(p->log.contains(LV2_LOG__Note, "Match loudness turned on: "),
          "width, match and delay: the log does not say Match loudness is on");
    p->gain = -20;
    heard(*p, {100, .1f, 0}, "Match loudness and Gain -20 dB");
    p->gain = 0;
    p->match_loudness = 0;
    settle(*p);
    check(p->log.contains(LV2_LOG__Note, "Match loudness turned off"),
          "width, match and delay: the log does not say Match loudness is off");

    // Reported: the latency port has it, and the dry sound, which Bypass plays,
    // comes with the filtered sound.
    p->report_filter_delay = 1;
    settle(*p);
    check(p->latency == 100 &&
              p->log.contains(LV2_LOG__Note, "filter's own delay, 100 frames, is now reported"),
          "width, match and delay: the latency reported is " + std::to_string(p->latency));
    heard(*p, {100, .5f, 0}, "with the delay reported, the filter");
    p->enabled = 0;
    heard(*p, {100, 1, 0}, "with the delay reported, Bypass");
    p->enabled = 1;
    // A new Latency adds to it, and a file with another delay has its own.
    p->latency_frames = 256;
    settle(*p);
    check(p->latency == 356, "width, match and delay: with Latency 256, the latency reported is " +
                                 std::to_string(p->latency));
    p->latency_frames = 0;
    settle(*p);
    p->set_filter(at_40.string());
    settle(*p);
    check(p->latency == 40 && p->log.contains(LV2_LOG__Note, "changed from 100 to 40 frames"),
          "width, match and delay: a file with another delay reports " +
              std::to_string(p->latency));
    heard(*p, {40, .5f, 0}, "a file with another delay");
    // Overtaken while its processor is being built: the newer file's plays.
    hold_at(*p, lv2::WorkerPoint::prepared, at_100);
    p->set_filter(at_40.string());
    p->run_empty();
    p->resume();
    settle(*p);
    check(p->latency == 40, "width, match and delay: an overtaken file's delay is reported");
    heard(*p, {40, .5f, 0}, "after an overtaken file");
    // A session while it plays, an empty one, and one restored before the start.
    auto other = with_file(world, host::Worker::threaded, at_100);
    const auto session = other->save();
    check(p->restore(session.all) == LV2_STATE_SUCCESS, "width, match and delay: restore");
    settle(*p);
    check(p->latency == 100,
          "width, match and delay: a session's filter reports " + std::to_string(p->latency));
    heard(*p, {100, .5f, 0}, "a session's filter");
    check(p->restore_empty() == LV2_STATE_SUCCESS, "width, match and delay: an empty session");
    settle(*p);
    check(p->latency == 0, "width, match and delay: with no filter, the latency reported is " +
                               std::to_string(p->latency));
    p->deactivate();
    check(p->restore(session.all) == LV2_STATE_SUCCESS, "width, match and delay: inactive restore");
    p->activate();
    p->run_empty();
    check(p->latency == 100,
          "width, match and delay: a start reports " + std::to_string(p->latency));
    p->report_filter_delay = 0;
    settle(*p);
    check(p->latency == 0, "width, match and delay: turned off, the latency reported is " +
                               std::to_string(p->latency));

    // Without a worker the next activation has it; unconnected, the ports keep
    // what they last held.
    auto q = worker_instance(world, host::Worker::none);
    check(q->restore(session.all) == LV2_STATE_SUCCESS, "width, match and delay: without a worker");
    q->activate();
    q->report_filter_delay = 1;
    q->width = 0;
    q->run_empty();
    check(q->latency == 0, "width, match and delay: without a worker, a delay reported at once");
    q->deactivate();
    q->connect_choices(false);
    q->activate();
    heard(*q, {100, .25f, .25f}, "unconnected ports");
    check(q->latency == 100, "width, match and delay: without a worker, the next start reports " +
                                 std::to_string(q->latency));
}

// PLUG-74 (john's audit of pull request 395): Estimated chosen while the
// host renders offline plays the same audio whether or not the plug-in has
// found this filter's figures before (the figure cache, PERF-47). The
// worker runs inside run(), as hosts run it while free-wheeling. The filter,
// new to this process, is 64 taps of 1/64 and two seconds of faint noise,
// so the estimate is well above Clip-safe's figure; the first render finds
// it at the load (PLUG-87), the second takes it from the cache.
void estimate_offline(host::World& world, const fs::path& work) {
    const auto path = work / "worker" / "estimate-offline.wav";
    fs::create_directories(path.parent_path());
    {
        fs::remove(path);
        std::vector<float> impulse(96000);
        std::fill_n(impulse.begin(), 64, 1.f / 64);
        std::uint32_t seed = 395;
        for (std::size_t t = 512; t < impulse.size(); ++t) {
            seed = 1664525 * seed + 1013904223;
            impulse[t] = (static_cast<float>(seed >> 8) / 16777216.f - .5f) * 2e-6f;
        }
        AudioWriter writer(path, {48000, 1}, OutputEncoding{Container::wav, SampleType::float32});
        writer.write(impulse);
        writer.close();
    }
    const auto render_with = [&](float mode) {
        auto p = with_file(world, host::Worker::synchronous, path);
        play_constant(*p, 1024);
        p->gain_mode = mode;
        return play_constant(*p, 4096);
    };
    // An instance that stays: lilv unloads the plug-in's library with the last
    // one, and the figure cache would go with it before the second render.
    const auto stays = worker_instance(world, host::Worker::synchronous);
    const auto cold = render_with(1), warm = render_with(1), clip_safe = render_with(2);
    check(cold == warm,
          "estimate offline: Estimated chosen in an offline render played other audio before "
          "the estimate was cached (at frame 768: " +
              std::to_string(cold[768]) + " against " + std::to_string(warm[768]) + ")");
    check(std::abs(cold.back() - clip_safe.back()) > .1f,
          "estimate offline: Estimated played Clip-safe's level, " + std::to_string(cold.back()));
}

// DIAG-10 (jrp, 21 November 2026): a pending setting has no value on the status port.
// With a filter playing, a Latency being applied leaves it at Active, as the
// filter plays on, and the host's log says what is happening. The worker
// pauses there, after logging. A new Gain mode plays at once (PLUG-87).
void pending_settings_stay_active(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    auto p = with_file(world, host::Worker::threaded, files.original);
    check(p->status == as_float(lv2::Status::running), "pending: the filter plays");

    p->pause_at(lv2::WorkerPoint::latency_built);
    p->latency_frames = 256;
    p->run_empty();
    p->wait_until_paused();
    const auto latency_out = play_constant(*p, 1024);
    check(p->status == as_float(lv2::Status::running) && p->latency == 0 &&
              close_to(latency_out.back(), .5),
          "pending: Active, at 0 frames, while a new Latency is applied");
    check(p->log.contains(LV2_LOG__Note,
                          "Latency 256 frames chosen; the plug-in keeps 0 frames while a "
                          "processor for it is built."),
          "pending: the log says the Latency is being applied");
    p->resume();
    settle(*p);
    check(p->status == as_float(lv2::Status::running) && p->latency == 256,
          "pending: Active at 256 frames once it plays");

    p->gain_mode = 1;
    p->run_empty();
    settle(*p);
    check(p->status == as_float(lv2::Status::running) &&
              p->log.contains(LV2_LOG__Note, "Gain mode set to Estimated"),
          "pending: Active once Estimated plays its figure");
}

// DIAG-23: an activation in Estimated plays the estimate from the first
// frame, and the log names that figure. Each filter is 64 taps of 1/64
// followed by two seconds of faint noise, seeded afresh so that no instance
// has cached its figures (PERF-47).
Configuration slow_estimate_filter(std::uint32_t seed) {
    std::vector<float> impulse(96000);
    std::fill_n(impulse.begin(), 64, 1.f / 64);
    for (std::size_t t = 512; t < impulse.size(); ++t) {
        seed = 1664525 * seed + 1013904223;
        impulse[t] = (static_cast<float>(seed >> 8) / 16777216.f - .5f) * 2e-6f;
    }
    return Configuration{
        48000, 2, 2, 0, {}, {}, {{impulse, {{0, 1}}, {{0, 1}}}, {impulse, {{1, 1}}, {{1, 1}}}}};
}
void activation_names_estimate(host::World& world) {
    const HostSettings estimated{0, 1, 0, GainMode::estimate};
    const auto expect = [](const Configuration& c) {
        const auto gains = filter_gains(c);
        if (!gains.estimate_db || !gains.no_clipping_db ||
            *gains.estimate_db - *gains.no_clipping_db < 3)
            throw std::runtime_error("activation names estimate: figures too close");
        return gains;
    };
    // Estimated chosen before the first activation, after a restore: the
    // activation chooses the mode and logs it.
    const auto first = slow_estimate_filter(23), second = slow_estimate_filter(2323);
    const auto first_gains = expect(first), second_gains = expect(second);
    auto p = instance(world, first);
    check(p->restore(state_of(first), chunk(world)) == LV2_STATE_SUCCESS,
          "activation names estimate: restore");
    p->gain_mode = 1;
    p->activate();
    const auto level = [](const FilterGains& g) { return std::pow(10.0, *g.estimate_db / 20); };
    const auto played = play_constant(*p, 512);
    check(close_to(played[256], level(first_gains)),
          "activation names estimate: Estimated plays from the first frame, " +
              std::to_string(played[256]));
    const auto line = "Gain mode set to Estimated: " + gain_words(estimated, &first_gains) + ".";
    check(p->log.contains(LV2_LOG__Note, line),
          "activation names estimate: the log does not say \"" + line + "\"");
    // Restored while inactive in Estimated: the restore found the new
    // filter's figures, so the activation plays its estimate at once.
    p->deactivate();
    check(p->restore(state_of(second), chunk(world)) == LV2_STATE_SUCCESS,
          "activation names estimate: restore while inactive");
    p->activate();
    const auto again = play_constant(*p, 512);
    check(close_to(again[256], level(second_gains)),
          "activation names estimate: a restored filter plays its estimate from the first "
          "frame, " +
              std::to_string(again[256]));
}

// ROBUST-17: blocks a host runs before activating Convolver or after
// deactivating it play silence with no processor and no fault, so the log
// says so, with how many, at the next start and stop; a run() with no
// frames (hosts read output ports that way) is not counted.
void skipped_runs_logged(host::World& world) {
    host::Plugin p(world, world.plugin(2, 2), 48000);
    check(p.instantiated(), "skipped runs: instantiation");
    const std::vector<float> ones(2 * 64, 1.f);
    const auto out = render(p, ones, 128, 64); // Two blocks before activation.
    check(std::all_of(out.begin(), out.end(), [](float v) { return v == 0.f; }),
          "skipped runs: blocks before activation did not play silence");
    p.run_empty();
    p.activate();
    const auto first = "The host asked Convolver to process 2 blocks while it was not running "
                       "(not started, or starting it failed), and Convolver played silence "
                       "there.";
    check(p.log.contains(LV2_LOG__Error, first),
          std::string("skipped runs: the log does not say \"") + first + "\"");
    render(p, ones, 64, 64); // Played: not counted.
    p.deactivate();
    check(!p.log.contains(LV2_LOG__Error, "process 1 block while"),
          "skipped runs: a block played while active was counted");
    render(p, ones, 64, 64);
    p.activate();
    check(p.log.contains(LV2_LOG__Error, "process 1 block while it was not running"),
          "skipped runs: a block after deactivation was not logged at the next start");
    p.deactivate();
}

// The invalid samples the log reports: "the host sent invalid samples
// (once)" or "(N times)".
std::uint64_t invalid_samples_reported(host::Plugin& p) {
    std::uint64_t reported = 0;
    const std::lock_guard lock(p.log.mutex);
    const std::string marker = "the host sent invalid samples (";
    for (const auto& m : p.log.messages) {
        const auto at = m.text.find(marker);
        if (at == std::string::npos)
            continue;
        const auto count = m.text.substr(at + marker.size());
        reported += count.rfind("once", 0) == 0 ? 1 : std::stoull(count);
    }
    return reported;
}

// DIAG-46 (the outside review of 19 December 2026): each invalid sample is
// reported exactly once, so the counts the log's lines give add up to the
// samples sent, never fewer (a report lost or held back) or more (given
// twice): on one processor, with one invalid sample in each of several runs,
// faster than the threaded worker reports them; on the processor a new
// Latency builds after the first's faults were reported, which counts from
// 0 again; and after the worker's queue refuses a report.
void fault_reports_once_each(host::World& world, const fs::path& work) {
    const auto files = worker_files(work);
    for (const auto mode :
         {host::Worker::synchronous, host::Worker::immediate, host::Worker::threaded}) {
        const auto label =
            "fault reports, worker mode " + std::to_string(static_cast<int>(mode)) + ": ";
        auto p = with_file(world, mode, files.original);
        {
            const std::lock_guard lock(p->log.mutex);
            p->log.messages.clear();
        }
        std::vector<float> invalid(2 * 64, 0.f);
        invalid[10] = std::numeric_limits<float>::quiet_NaN();
        const auto send = [&](int runs) {
            for (int i = 0; i < runs; ++i)
                static_cast<void>(render(*p, invalid, 64, 64));
            settle(*p);
            settle(*p);
        };
        constexpr int first = 12, replaced = 3;
        send(first);
        const auto reported = invalid_samples_reported(*p);
        check(reported == first, label + std::to_string(reported) +
                                     " invalid samples reported for " + std::to_string(first) +
                                     " sent");
        // A new processor counts from 0, below the total already reported.
        p->latency_frames = 256;
        settle(*p);
        settle(*p);
        check(p->latency == 256, label + "the new Latency plays");
        send(replaced);
        const auto more = invalid_samples_reported(*p) - reported;
        check(more == replaced, label + std::to_string(more) + " invalid samples reported for " +
                                    std::to_string(replaced) + " sent to the new processor");
        // run() puts back the total it recorded, so the next run() asks again.
        p->schedules_to_fail = 1;
        static_cast<void>(render(*p, invalid, 64, 64));
        p->schedules_to_fail = 0;
        settle(*p);
        settle(*p);
        const auto refused = invalid_samples_reported(*p) - reported - more;
        check(refused == 1, label + std::to_string(refused) +
                                " invalid samples reported for 1 sent while the queue refused");
    }
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::cerr << "usage: " << argv[0]
                  << " BUNDLE_DIRECTORY EXAMPLES/first-use CONVOLVER_PRESET WORK_DIRECTORY "
                     "[CASE...]\n";
        return 2;
    }
    try {
        host::World world(argv[1]);
        const fs::path examples = argv[2], tool = argv[3], work = argv[4];
        fs::create_directories(work);
        std::vector<Fixture> fixtures;
        for (const auto& [name, source] :
             {std::pair<std::string, fs::path>{"mono", examples / "mono" / "impulse.wav"},
              {"stereo", examples / "stereo" / "filter.cfg"},
              {"crossover", examples / "crossover" / "filter.cfg"}})
            fixtures.push_back({name, source, load_configuration(source),
                                read_audio(source.parent_path() / "input.wav")});
        // TEST-4: the arguments after the four above name the cases to run
        // (select_cases()), all of them when none is given. A case that
        // throws fails alone; check() counts the others' failed checks.
        std::vector<convolver::test::Case> cases{
            {"bundle", [&] { bundle(world); }},
            {"instantiation", [&] { instantiation(world); }},
            {"worker_loads", [&] { worker_loads(world, work); }},
            {"refused_responses", [&] { refused_responses(world, work); }},
            {"rechosen_files", [&] { rechosen_files(world, work); }},
            {"settings_ports", [&] { settings_ports(world, work); }},
            {"width_match_and_delay", [&] { width_match_and_delay(world, work); }},
            {"estimate_offline", [&] { estimate_offline(world, work); }},
            {"pending_settings_stay_active", [&] { pending_settings_stay_active(world, work); }},
            {"activation_names_estimate", [&] { activation_names_estimate(world); }},
            {"skipped_runs_logged", [&] { skipped_runs_logged(world); }},
            {"fault_reports_once_each", [&] { fault_reports_once_each(world, work); }},
            {"oversized_files", [&] { oversized_files(world, work); }},
            {"damaged_messages", [&] { damaged_messages(world, work); }},
            {"path_state", [&] { path_state(world, work); }},
            {"refused_first_loads", [&] { refused_first_loads(world, work); }},
            {"preset_name_state", [&] { preset_name_state(world, work); }},
            {"pair_state", [&] { pair_state(world, work); }},
            {"filter_slot", [&] { filter_slot(world); }},
            {"output_settings_state", [&] { output_settings_state(world, work); }},
            {"restored_list", [&] { restored_list(world, work); }},
            {"mismatch_status", [&] { mismatch_status(world, work); }},
            {"empty_state_resets", [&] { empty_state_resets(world, work); }},
        };
        for (const auto& f : fixtures)
            if (f.name == "crossover")
                cases.push_back({"wider_inputs", [&] { wider_inputs(world, f); }});
        for (const auto& f : fixtures)
            if (f.name == "stereo")
                cases.push_back({"foreign_settings", [&] { foreign_settings(world, f); }});
        for (const auto& f : fixtures) {
            cases.push_back({"status_and_log/" + f.name, [&] { status_and_log(world, f); }});
            cases.push_back({"presets/" + f.name, [&] { presets(world, f, tool, work); }});
            cases.push_back({"callback_sizes/" + f.name, [&] { callback_sizes(world, f); }});
        }
        std::vector<const char*> names{argv[0]};
        names.insert(names.end(), argv + 5, argv + argc);
        failures += static_cast<int>(
            convolver::test::run_selected(cases, static_cast<int>(names.size()), names.data()));
    } catch (const std::exception& e) {
        std::cout << "FAIL  " << e.what() << '\n';
        return 1;
    }
    std::cout << "LV2 adapter tests: " << failures << " failed; worst error against the oracle "
              << worst << '\n';
    return failures ? 1 : 0;
}
