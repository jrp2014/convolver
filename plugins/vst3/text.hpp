// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-35: Convolver's UTF-8 text as VST3's UTF-16 String128.
#pragma once
#include "pluginterfaces/vst/vsttypes.h"
#include "utf8.hpp"
#include <cstddef>
#include <string>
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
// A terminated UTF-16 `text` as UTF-8, likewise without shared state, for a
// parameter's own value text shown by the Linux window. Half of a surrogate
// pair on its own becomes U+FFFD.
inline std::string from_string128(const Steinberg::Vst::TChar* text) {
    std::string out;
    const auto unit = [&](std::size_t i) noexcept {
        return static_cast<unsigned>(static_cast<char16_t>(text[i]));
    };
    for (std::size_t i = 0; i < string128_units + 1 && text[i]; ++i) {
        unsigned cp = unit(i);
        if (cp >= 0xD800U && cp < 0xDC00U && i < string128_units && unit(i + 1) >= 0xDC00U &&
            unit(i + 1) < 0xE000U) {
            cp = 0x10000U + ((cp - 0xD800U) << 10) + (unit(i + 1) - 0xDC00U);
            ++i;
        } else if (cp >= 0xD800U && cp < 0xE000U) {
            cp = 0xFFFDU;
        }
        if (cp < 0x80U) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800U) {
            out += static_cast<char>(0xC0U | (cp >> 6));
            out += static_cast<char>(0x80U | (cp & 0x3FU));
        } else if (cp < 0x10000U) {
            out += static_cast<char>(0xE0U | (cp >> 12));
            out += static_cast<char>(0x80U | ((cp >> 6) & 0x3FU));
            out += static_cast<char>(0x80U | (cp & 0x3FU));
        } else {
            out += static_cast<char>(0xF0U | (cp >> 18));
            out += static_cast<char>(0x80U | ((cp >> 12) & 0x3FU));
            out += static_cast<char>(0x80U | ((cp >> 6) & 0x3FU));
            out += static_cast<char>(0x80U | (cp & 0x3FU));
        }
    }
    return out;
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
