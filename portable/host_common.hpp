// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Small rules that HostFilter (host.cpp), HostProcessor (host_processor.cpp)
// and the reader of chosen files (filter_file.cpp) share. Private.
#include "advice.hpp"
#include "convolver/host.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace convolver::detail {
// Status of the accepted filter independently of the last request to replace it,
// Silent (DIAG-40) as host_status_value() gives it.
HostStatus playback_status(const HostFilter&, const std::optional<HostLayout>& host,
                           const HostSettings&, bool bypassed) noexcept;

// VST3-9: a host rate that is not a whole number of hertz, which `filter`
// (its name, starting the sentence), made for `rate`, cannot match.
Advice fractional_rate_advice(const std::string& filter, int rate, const HostLayout& host);
// DIAG-41: the settings of `host` that a refusal names (HostFailure::host):
// its rate, its channels or both; the others 0.
inline HostLayout named_settings(const HostLayout& host, bool rate, bool channels) {
    HostLayout named;
    if (rate) {
        named.sample_rate = host.sample_rate;
        named.fractional_rate = host.fractional_rate;
    }
    if (channels) {
        named.inputs = host.inputs;
        named.outputs = host.outputs;
    }
    return named;
}

inline bool mono_on_each_channel(std::size_t inputs, std::size_t outputs,
                                 const HostLayout& host) noexcept {
    return inputs == 1 && outputs == 1 && host.inputs >= 2 && host.inputs == host.outputs;
}
inline bool channels_fit(std::size_t inputs, std::size_t outputs, const HostLayout& host) noexcept {
    return (inputs <= host.inputs && outputs == host.outputs) ||
           mono_on_each_channel(inputs, outputs, host);
}

// A playing filter's own answer: a dry signal only with equal counts (PLUG-23)
// and every output fed by the input of its own number (PLUG-130; `own_inputs`
// is kernel_sums()'s). A crossover laid out with as many inputs as outputs
// feeds some driver from another input; that driver's own input may carry
// full-range sound the filter never sends it.
inline bool own_dry(const Configuration& c, bool own_inputs) noexcept {
    return c.input_channels == c.output_channels && own_inputs;
}
// EDGE-26: Width may only mix the two sides of a stereo filter that
// can play dry. Use the layout as played, including a mono filter copied
// to each host channel. Playback ramps protection separately.
struct WidthRule {
    std::size_t inputs, outputs;
    bool dry;
    bool applies() const noexcept {
        return dry && inputs == 2 && outputs == 2;
    }
};
inline WidthRule width_rule(const Configuration& c, bool dry,
                            const std::optional<HostLayout>& host = {}) noexcept {
    if (host && plays_on_each_channel(c, *host))
        return {host->inputs, host->outputs, dry};
    return {c.input_channels, c.output_channels, dry};
}

inline float gain_from_db(double db) noexcept {
    return static_cast<float>(std::pow(10.0, db / 20));
}
inline double clamp_gain_db(double db) noexcept {
    return std::isnan(db) ? 0 : std::clamp(db, min_gain_db, max_gain_db);
}
inline double clamp_mix(double mix) noexcept {
    return std::isnan(mix) ? 1 : std::clamp(mix, 0.0, 1.0);
}
inline double clamp_width(double width) noexcept {
    return std::isnan(width) ? 1 : std::clamp(width, 0.0, max_width);
}
// "2 inputs and 1 output".
inline std::string counts(std::size_t inputs, std::size_t outputs) {
    const auto count = [](std::size_t n, const char* noun) {
        return std::to_string(n) + " " + noun + (n == 1 ? "" : "s");
    };
    return count(inputs, "input") + " and " + count(outputs, "output");
}
} // namespace convolver::detail
