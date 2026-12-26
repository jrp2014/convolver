// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-55 (jrp's review of 7bd024f): numbers written for people and read back,
// always with a decimal point. printf and strtod follow the process's
// LC_NUMERIC, which a plug-in shares with its host: a host running in a
// German or French locale made "-6.0" read "-6,0", left its trailing zero in
// place and turned "-0.0" into "-0,0", and a window parsing such text back
// placed the dimmed Gain slider at the wrong value. These use the classic
// locale whatever the host chose. Not for the audio thread (they allocate).
#pragma once
#include <algorithm>
#include <array>
#include <cfenv>
#include <charconv>
#include <cmath>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

namespace convolver::detail {
// The stream the fast path below replaced, which writes what printf writes in
// the C locale.
inline std::string stream_text(double value, std::chars_format format, int precision, bool plus) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    if (plus)
        out << std::showpos;
    if (format == std::chars_format::fixed)
        out << std::fixed;
    out.precision(precision);
    out << value;
    return out.str();
}
// std::to_chars with a precision writes printf's digits and never reads the
// locale (PERF-33: an open window writes these every half second, which
// took a stream and a locale each time). `plus` adds the sign printf's "+"
// flag would: to every value whose sign bit is clear, as to_chars writes
// the minus for the others. Two cases keep the stream, so the text stays
// byte for byte what it was (jrp's review of 1c80888): to_chars always
// rounds to nearest, where the stream follows the floating-point rounding
// mode (upward, 1.25 to one place is "1.3"); and it writes NaN and infinity
// its own way (with the sign, "+nan", where macOS's stream writes "nan").
inline std::string printf_text(double value, std::chars_format format, int precision, bool plus) {
    if (!std::isfinite(value) || std::fegetround() != FE_TONEAREST)
        return stream_text(value, format, precision, plus);
    // A sign, 309 integer digits, the point and the places: room for any
    // double with the few places the callers ask for.
    std::array<char, 400> digits{};
    char* first = digits.data();
    if (plus && !std::signbit(value))
        *first++ = '+';
    const std::to_chars_result result =
        std::to_chars(first, digits.data() + digits.size(), value, format, precision);
    if (result.ec != std::errc())
        return stream_text(value, format, precision, plus);
    return {digits.data(), result.ptr};
}
// As printf's "%.*f" (and "%+.*f" with `plus`) in the C locale.
inline std::string fixed_text(double value, int places, bool plus = false) {
    return printf_text(value, std::chars_format::fixed, places, plus);
}
// As printf's "%.*g" (and "%+.*g" with `plus`) in the C locale.
inline std::string general_text(double value, int significant, bool plus = false) {
    return printf_text(value, std::chars_format::general, significant, plus);
}
// `ascii` with a true minus sign when it starts with "-", as the plug-in
// windows' controls write negative figures.
inline std::string signed_text(std::string ascii) {
    if (ascii.starts_with('-'))
        ascii.replace(0, 1, "\u2212");
    return ascii;
}
// The decimal number `text` starts with, after any spaces, read the same way
// whatever follows it; none for text that does not start with one. Only the
// number's own characters reach the stream: libc++ (macOS) also takes in
// letters that hexadecimal numbers use, and so refused "-6dB".
inline std::optional<double> decimal_value(std::string_view text) {
    text.remove_prefix(std::min(text.size(), text.find_first_not_of(" \t\r\n\v\f")));
    const auto digits = [&](std::size_t from) {
        return std::min(text.size(), text.find_first_not_of("0123456789", from));
    };
    const auto sign = [&](std::size_t from) {
        return from + (from < text.size() && (text[from] == '+' || text[from] == '-'));
    };
    auto end = digits(sign(0));
    if (end < text.size() && text[end] == '.')
        end = digits(end + 1);
    if (end < text.size() && (text[end] == 'e' || text[end] == 'E')) {
        const auto power = sign(end + 1);
        if (const auto last = digits(power); last > power)
            end = last;
    }
    std::istringstream in{std::string(text.substr(0, end))};
    in.imbue(std::locale::classic());
    double value = 0;
    in >> value;
    return in.fail() ? std::nullopt : std::optional(value);
}
} // namespace convolver::detail
