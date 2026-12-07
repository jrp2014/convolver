// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-3: the four routes of a four-channel IR file played as true stereo,
// written once for the loader, --inspect and the plug-ins' Routing line
// (jrp's review of 547e2dd, §2). Private to Convolver.
#include "convolver/engine.hpp"
#include <array>
#include <cstddef>
#include <initializer_list>
#include <stdexcept>

namespace convolver::detail {
struct TrueStereoRoute {
    std::size_t input, output;
};
// The file's channel i, in order: left to left, left to right, right to left,
// right to right (Steinberg's REVerence, SIR3, IR.lv2's convert4chan).
inline constexpr std::array<TrueStereoRoute, 4> true_stereo_routes{
    {{0, 0}, {0, 1}, {1, 0}, {1, 1}}};
// EDGE-1: whether `c` has the shape decode_audio_filter() gives an IR file
// read as it is: N inputs and N outputs, all undelayed (no delays listed is
// none), and path i taking
// input i to output i at unity, so the default routings (as_true_stereo())
// may lay it out. A saved list's entry marked as such a file is refused
// unless it has this shape.
inline bool read_as_is(const Configuration& c) noexcept {
    const auto n = c.input_channels;
    if (n == 0 || c.output_channels != n || c.paths.size() != n)
        return false;
    for (const auto* delays : {&c.input_delays, &c.output_delays})
        for (const auto d : *delays)
            if (d != 0)
                return false;
    for (std::size_t i = 0; i < n; ++i) {
        const auto& p = c.paths[i];
        if (p.inputs.size() != 1 || p.outputs.size() != 1 || p.inputs[0].channel != i ||
            p.outputs[0].channel != i || p.inputs[0].gain != 1 || p.outputs[0].gain != 1)
            return false;
    }
    return true;
}
// The four paths of a four-channel IR file read as it is (path i holds the
// file's channel i) routed as true stereo, on two channels. Not for the
// audio thread.
inline Configuration as_true_stereo(Configuration c) {
    if (c.input_channels != 4 || c.output_channels != 4 || c.paths.size() != 4)
        throw std::invalid_argument("only a four-channel IR file plays as true stereo");
    for (std::size_t i = 0; i < 4; ++i) {
        c.paths[i].inputs = {{true_stereo_routes[i].input, 1}};
        c.paths[i].outputs = {{true_stereo_routes[i].output, 1}};
    }
    c.input_channels = c.output_channels = 2;
    c.input_delays.assign(2, 0);
    c.output_delays.assign(2, 0);
    c.channel_mask = 0;
    return c;
}
} // namespace convolver::detail
