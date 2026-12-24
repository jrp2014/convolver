// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"
#include "convolver_identities.hpp"
#include <array>
#include <bit>
#include <clap/clap.h>
#include <cstdio>
#include <cstring>

namespace convolver::clap_adapter {
inline bool is(const char* a, const char* b) noexcept {
    return a && std::strcmp(a, b) == 0;
}
inline bool supported(const clap_ambisonic_config_t* c) noexcept {
    return c && c->ordering == CLAP_AMBISONIC_ORDERING_ACN &&
           (c->normalization == CLAP_AMBISONIC_NORMALIZATION_SN3D ||
            c->normalization == CLAP_AMBISONIC_NORMALIZATION_N3D);
}
inline bool supported_mask(uint64_t m) noexcept {
    return m && (m >> identity::speakers.size()) == 0 && std::popcount(m) <= identity::max_channels;
}
struct Port {
    uint32_t channels = 2;
    const char* type = CLAP_PORT_STEREO;
    uint32_t mask = 0;
    clap_ambisonic_config_t ambi{CLAP_AMBISONIC_ORDERING_ACN, CLAP_AMBISONIC_NORMALIZATION_SN3D};

    static Port fixed(int n, identity::Meaning meaning) {
        Port p;
        p.channels = static_cast<uint32_t>(n);
        if (meaning == identity::Meaning::ambisonic)
            p.type = CLAP_PORT_AMBISONIC;
        else if (n == 1)
            p.type = CLAP_PORT_MONO;
        else if (n != 2)
            p.type = nullptr;
        return p;
    }
    bool configure(const clap_audio_port_configuration_request_t& r) {
        if (r.port_index || !r.channel_count || r.channel_count > identity::max_channels)
            return false;
        *this = Port{};
        channels = r.channel_count;
        if (!r.port_type || !*r.port_type)
            type = nullptr;
        else if (is(r.port_type, CLAP_PORT_MONO) && channels == 1)
            type = CLAP_PORT_MONO;
        else if (is(r.port_type, CLAP_PORT_STEREO) && channels == 2)
            type = CLAP_PORT_STEREO;
        else if (is(r.port_type, CLAP_PORT_AMBISONIC) &&
                 (channels == 4 || channels == 9 || channels == 16)) {
            const auto* a = static_cast<const clap_ambisonic_config_t*>(r.port_details);
            if (!supported(a))
                return false;
            type = CLAP_PORT_AMBISONIC;
            ambi = *a;
        } else if (is(r.port_type, CLAP_PORT_SURROUND) && r.port_details) {
            type = CLAP_PORT_SURROUND;
            const auto* map = static_cast<const uint8_t*>(r.port_details);
            // The core consumes WAV order. Refuse a permutation instead of silently rerouting.
            for (uint32_t i = 0; i < channels; ++i) {
                if (map[i] >= identity::speakers.size() || (i && map[i] <= map[i - 1]))
                    return false;
                mask |= 1u << map[i];
            }
        } else
            return false;
        return true;
    }
};
struct Ports {
    Port input, output;
    const Port& get(bool in) const {
        return in ? input : output;
    }
    HostLayout layout(double rate) const {
        HostLayout result{0, input.channels, output.channels, input.mask, output.mask};
        set_host_rate(result, rate);
        return result;
    }
    bool info(bool in, uint32_t index, clap_audio_port_info_t* out) const {
        if (index || !out)
            return false;
        const auto& p = get(in);
        *out = {};
        out->id = in ? 0u : 1u;
        std::snprintf(out->name, sizeof(out->name), "%s", in ? "Input" : "Output");
        out->flags = CLAP_AUDIO_PORT_IS_MAIN | CLAP_AUDIO_PORT_SUPPORTS_64BITS |
                     CLAP_AUDIO_PORT_REQUIRES_COMMON_SAMPLE_SIZE;
        out->channel_count = p.channels;
        out->port_type = p.type;
        out->in_place_pair = input.channels == output.channels && input.type == output.type &&
                                     input.mask == output.mask &&
                                     input.ambi.normalization == output.ambi.normalization
                                 ? (in ? 1u : 0u)
                                 : CLAP_INVALID_ID;
        return true;
    }
    static Ports fixed(const identity::Layout& l) {
        return {Port::fixed(l.inputs, l.input), Port::fixed(l.outputs, l.output)};
    }
    // Encode both counts and the meaning, so reordering the registry never changes an ID.
    static clap_id id(const identity::Layout& l) {
        return static_cast<clap_id>((l.input == identity::Meaning::ambisonic ? 65536 : 0) +
                                    256 * l.inputs + l.outputs);
    }
    static bool config(const clap_plugin_t*, uint32_t i, clap_audio_ports_config_t* out) {
        if (i >= identity::fixed_layouts.size() || !out)
            return false;
        const auto& l = identity::fixed_layouts[i];
        auto ports = fixed(l);
        *out = {};
        out->id = id(l);
        std::snprintf(out->name, sizeof(out->name), "%s", l.id.data());
        out->input_port_count = out->output_port_count = 1;
        out->has_main_input = out->has_main_output = true;
        out->main_input_channel_count = ports.input.channels;
        out->main_output_channel_count = ports.output.channels;
        out->main_input_port_type = ports.input.type;
        out->main_output_port_type = ports.output.type;
        return true;
    }
    bool configure(const clap_audio_port_configuration_request_t* requests, uint32_t count,
                   bool apply) {
        if (!requests || !count || count > 2 ||
            (count == 2 && requests[0].is_input == requests[1].is_input))
            return false;
        auto next = *this;
        for (uint32_t i = 0; i < count; ++i) {
            const auto& r = requests[i];
            if (!(r.is_input ? next.input : next.output).configure(r))
                return false;
        }
        if (apply)
            *this = next;
        return true;
    }
};
} // namespace convolver::clap_adapter
