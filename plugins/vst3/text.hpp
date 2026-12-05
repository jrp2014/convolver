// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-35: Convolver's UTF-8 text as VST3's UTF-16 String128.
#pragma once
#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "utf8.hpp"
#include <cstddef>
#include <string>
#include <string_view>

namespace convolver::vst3 {
// The UTF-16 units a String128 holds before its terminator.
inline constexpr std::size_t string128_units = 127;

// `text` in `out`, converted by the SDK's StringConvert and cut after the
// last whole character that fits string128_units: a character outside the
// Basic Multilingual Plane takes two units (a surrogate pair), which are
// kept or dropped together. The SDK's String128 conversion writes nothing
// for text that does not fit, and throws for text that is not UTF-8, so
// each byte that does not start a well-formed character becomes U+FFFD
// first. Empty if the conversion fails all the same (memory). The SDK
// converts with one std::wstring_convert for the whole module, which two
// calls at once would share, so call this only on the UI thread, where
// VST3 calls the edit controller.
inline void to_string128(std::string_view text, Steinberg::Vst::String128 out) noexcept {
    out[0] = 0;
    try {
        std::string fitted;
        std::size_t units = 0;
        while (!text.empty()) {
            const auto length = detail::utf8_character_length(text);
            const std::size_t needs = length == 4 ? 2 : 1;
            if (units + needs > string128_units)
                break;
            fitted.append(length ? text.substr(0, length) : std::string_view("\xEF\xBF\xBD"));
            units += needs;
            text.remove_prefix(length ? length : 1);
        }
        if (!Steinberg::Vst::StringConvert::convert(fitted, out))
            out[0] = 0;
    } catch (...) {
        out[0] = 0;
    }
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
