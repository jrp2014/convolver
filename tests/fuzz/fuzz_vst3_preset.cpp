// SPDX-License-Identifier: GPL-2.0-or-later
// ROBUST-18: .vstpreset reading (read_vst3_preset and read_vst3_filter_name,
// as convolver-preset and the plug-in windows read a preset) and the VST3
// controller state ("CVCS", decode_controller_state, as Controller::setState
// reads it). A preset is accepted or refused with std::invalid_argument or
// std::length_error; an accepted one written again by vst3_preset() reads
// back to the same state and filter name. Any controller state decodes, and
// a name it gives encodes and decodes to itself.
#include "presets.hpp"
#include "vst3_controller_state.hpp"
#include <cstdint>
#include <cstdlib>
#include <span>
#include <stdexcept>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    namespace presets = convolver::presets;
    namespace vst3 = convolver::vst3;
    const std::span<const std::byte> bytes(reinterpret_cast<const std::byte*>(data), size);
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    const auto same = [](const vst3::ControllerState& a, const vst3::ControllerState& b) {
        return a.name == b.name && a.identity == b.identity;
    };
    const auto controller = vst3::decode_controller_state(text);
    if (controller.name.empty() != controller.identity.empty() ||
        (!controller.name.empty() &&
         !same(vst3::decode_controller_state(vst3::encode_controller_state(controller)),
               controller)))
        std::abort();
    try {
        const auto state = presets::read_vst3_preset(bytes);
        const auto name = presets::read_vst3_filter_name(bytes);
        try { // An accepted preset always writes and reads back.
            const auto again = presets::vst3_preset(state, name);
            if (convolver::encode_host_state(presets::read_vst3_preset(again)) !=
                    convolver::encode_host_state(state) ||
                !same(presets::read_vst3_filter_name(again), name))
                std::abort();
        } catch (const std::logic_error&) {
            std::abort();
        }
    } catch (const std::invalid_argument&) {
    } catch (const std::length_error&) {
    }
    // A damaged chunk list gives no name, never a failure.
    (void)presets::read_vst3_filter_name(bytes);
    return 0;
}
