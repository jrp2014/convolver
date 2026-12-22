// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"
#include "convolver_identities.hpp"
#include "host_report.hpp"
#include <atomic>
#include <charconv>
#include <clap/clap.h>
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>

namespace convolver::clap_adapter {
enum Index : size_t { gain, mix, bypass, latency, mode, status, parameter_count };
struct Parameter {
    clap_id id;
    const char* name;
    uint32_t flags;
    double minimum, maximum, initial;
};
constexpr uint32_t enumeration = CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_ENUM;
constexpr std::array<Parameter, parameter_count> parameters{
    {{identity::vst3_gain_parameter_id, "Gain", CLAP_PARAM_IS_AUTOMATABLE, min_gain_db, max_gain_db,
      0},
     {identity::vst3_mix_parameter_id, "Mix", CLAP_PARAM_IS_AUTOMATABLE, 0, 100, 100},
     {identity::vst3_bypass_parameter_id, "Bypass",
      CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_BYPASS, 0, 1, 0},
     {identity::vst3_latency_parameter_id, "Latency", enumeration, 0, host_latencies.size() - 1, 0},
     {identity::vst3_gain_mode_parameter_id, "Gain mode", enumeration, 0, gain_mode_count - 1, 0},
     {identity::vst3_status_parameter_id, "Status", enumeration | CLAP_PARAM_IS_READONLY, 0,
      host_status_names.size() - 1, static_cast<double>(HostStatus::no_filter)}}};
inline size_t index_of(clap_id id) noexcept {
    for (size_t i = 0; i < parameters.size(); ++i)
        if (parameters[i].id == id)
            return i;
    return parameter_count;
}
inline bool info(const clap_plugin_t*, uint32_t i, clap_param_info_t* out) {
    if (i >= parameters.size() || !out)
        return false;
    const auto& p = parameters[i];
    *out = {};
    out->id = p.id;
    out->flags = p.flags;
    out->min_value = p.minimum;
    out->max_value = p.maximum;
    out->default_value = p.initial;
    std::snprintf(out->name, sizeof(out->name), "%s", p.name);
    return true;
}
inline bool format(const clap_plugin_t*, clap_id id, double value, char* out, uint32_t length) {
    const auto i = index_of(id);
    if (i == parameter_count || !out || !length || !std::isfinite(value))
        return false;
    value = std::clamp(value, parameters[i].minimum, parameters[i].maximum);
    if (i == gain || i == mix) {
        auto end = out + length - 1;
        auto r = std::to_chars(out, end, value);
        if (r.ec != std::errc{})
            return false;
        auto unit = i == gain ? " dB" : " %";
        while (*unit && r.ptr < end)
            *r.ptr++ = *unit++;
        *r.ptr = 0;
        return !*unit;
    }
    const auto n = static_cast<size_t>(value);
    int written;
    if (i == latency)
        written = std::snprintf(out, length, "%zu frames", host_latencies[n]);
    else {
        const auto* label = i == status ? host_status_names[n]
                            : i == mode ? gain_mode_label(static_cast<GainMode>(n))
                            : n         ? "On"
                                        : "Off";
        written = std::snprintf(out, length, "%s", label);
    }
    return written >= 0 && static_cast<uint32_t>(written) < length;
}
inline bool parse(const clap_plugin_t* plugin, clap_id id, const char* input, double* out) try {
    const auto i = index_of(id);
    if (i == parameter_count || !input || !out)
        return false;
    const auto& p = parameters[i];
    std::string_view s(input);
    constexpr std::string_view pending = " (Latency changes on restart)";
    if (i == status && s.ends_with(pending))
        s.remove_suffix(pending.size());
    if (p.flags & CLAP_PARAM_IS_STEPPED) {
        char text[128];
        for (double n = 0; n <= p.maximum; ++n) {
            if (format(plugin, id, n, text, sizeof(text)) && s == text) {
                *out = n;
                return true;
            }
        }
        return false;
    }
    // Floating-point from_chars needs macOS 26. Parse on the main thread
    // in the classic locale, consuming everything except the optional unit.
    const std::string_view unit = i == gain ? " dB" : " %";
    if (s.ends_with(unit))
        s.remove_suffix(unit.size());
    if (s.starts_with('+'))
        return false;
    std::istringstream number{std::string(s)};
    number.imbue(std::locale::classic());
    double v;
    if (!(number >> std::noskipws >> v) || !number.eof() || !std::isfinite(v) || v < p.minimum ||
        v > p.maximum)
        return false;
    *out = v;
    return true;
} catch (...) {
    return false;
}
struct Values {
    std::array<std::atomic<double>, parameter_count> data{};
    Values() {
        for (size_t i = 0; i < data.size(); ++i)
            data[i] = parameters[i].initial;
    }
    double operator[](size_t i) const noexcept {
        return data[i].load();
    }
    HostSettings settings() const noexcept {
        return {(*this)[gain], (*this)[mix] / 100,
                host_latencies[static_cast<size_t>((*this)[latency])],
                static_cast<GainMode>(static_cast<int>((*this)[mode]))};
    }
    bool bypassed() const noexcept {
        return (*this)[bypass] != 0;
    }
    void take(const HostChange& change) noexcept {
        if (change.bypass)
            data[bypass] = *change.bypass ? 1 : 0;
        if (const auto& s = change.settings) {
            data[gain] = s->gain_db;
            data[mix] = s->mix * 100;
            data[mode] = static_cast<double>(s->gain_mode);
            const auto pos = std::ranges::find(host_latencies, s->latency);
            if (pos != host_latencies.end())
                data[latency] = static_cast<double>(pos - host_latencies.begin());
        }
    }
};
} // namespace convolver::clap_adapter
