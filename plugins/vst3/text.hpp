// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-35: Convolver's UTF-8 text as VST3's UTF-16 String128.
#pragma once
#include "pluginterfaces/vst/vsttypes.h"
#include "utf8.hpp"
#include <cstddef>
#include <string_view>

namespace convolver::vst3 {
// The UTF-16 units a String128 holds before its terminator.
inline constexpr std::size_t string128_units = 127;

// `text` in `out`, encoded directly from UTF-8 to UTF-16 without shared state
// (VST3-39) and cut after the last whole character that fits string128_units:
// a character outside the Basic Multilingual Plane takes two units (a
// surrogate pair), which are kept or dropped together. Each byte that does
// not start a well-formed UTF-8 character becomes U+FFFD.
inline void to_string128(std::string_view text, Steinberg::Vst::String128 out) noexcept {
    std::size_t units = 0;
    while (!text.empty()) {
        const auto length = detail::utf8_character_length(text);
        const std::size_t needs = length == 4 ? 2 : 1;
        if (units + needs > string128_units)
            break;
        const auto byte = [&](std::size_t i) noexcept {
            return static_cast<unsigned char>(text[i]);
        };
        if (length == 0) {
            out[units++] = static_cast<Steinberg::Vst::TChar>(0xFFFD);
            text.remove_prefix(1);
        } else if (length == 1) {
            out[units++] = static_cast<Steinberg::Vst::TChar>(byte(0));
            text.remove_prefix(1);
        } else if (length == 2) {
            const unsigned cp = (static_cast<unsigned>(byte(0) & 0x1FU) << 6) | (byte(1) & 0x3FU);
            out[units++] = static_cast<Steinberg::Vst::TChar>(cp);
            text.remove_prefix(2);
        } else if (length == 3) {
            const unsigned cp = (static_cast<unsigned>(byte(0) & 0x0FU) << 12) |
                                (static_cast<unsigned>(byte(1) & 0x3FU) << 6) | (byte(2) & 0x3FU);
            out[units++] = static_cast<Steinberg::Vst::TChar>(cp);
            text.remove_prefix(3);
        } else {
            const unsigned cp =
                ((static_cast<unsigned>(byte(0) & 0x07U) << 18) |
                 (static_cast<unsigned>(byte(1) & 0x3FU) << 12) |
                 (static_cast<unsigned>(byte(2) & 0x3FU) << 6) | (byte(3) & 0x3FU)) -
                0x10000U;
            out[units++] = static_cast<Steinberg::Vst::TChar>(0xD800U + (cp >> 10));
            out[units++] = static_cast<Steinberg::Vst::TChar>(0xDC00U + (cp & 0x3FFU));
            text.remove_prefix(4);
        }
    }
    out[units] = 0;
}
// Whether the host's terminated UTF-16 `text` is exactly the ASCII `token`,
// unit for unit: for fixed SDK words such as StateType::kProject, which
// need no conversion.
inline bool is_token(const Steinberg::Vst::TChar* text, std::string_view token) noexcept {
    for (std::size_t i = 0; i < token.size(); ++i)
        if (text[i] != static_cast<Steinberg::Vst::TChar>(static_cast<unsigned char>(token[i])))
            return false;
    return text[token.size()] == 0;
}
} // namespace convolver::vst3
