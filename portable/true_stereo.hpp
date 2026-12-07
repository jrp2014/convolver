// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-3: the four routes of a four-channel IR file played as true stereo,
// written once for the loader, --inspect and the plug-ins' Routing line
// (jrp's review of 547e2dd, §2). Private to Convolver.
#include "convolver/engine.hpp"
#include <array>
#include <cstddef>
#include <stdexcept>

namespace convolver::detail {
struct TrueStereoRoute {
    std::size_t input, output;
};
// The file's channel i, in order: left to left, left to right, right to left,
// right to right (Steinberg's REVerence, SIR3, IR.lv2's convert4chan).
inline constexpr std::array<TrueStereoRoute, 4> true_stereo_routes{
    {{0, 0}, {0, 1}, {1, 0}, {1, 1}}};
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
