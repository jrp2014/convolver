// SPDX-License-Identifier: GPL-2.0-or-later
// Legacy configuration text grammar with physical source locations. This file has
// no filesystem or audio decoder access; config.cpp resolves references.
#include "config_parse.hpp"
#include "advice.hpp"
#include "convolver/engine.hpp"
#include "decimal_text.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <locale>
#include <optional>
#include <sstream>

namespace convolver::detail {
ConfigurationError::ConfigurationError(std::string code, SourceLocation location, Advice reason)
    : std::runtime_error(reason.problem), Advised(reason), code_(std::move(code)),
      location_(std::move(location)), reason_(std::move(reason)) {
    format();
}
const char* ConfigurationError::what() const noexcept {
    return message_.c_str();
}
void ConfigurationError::included_from(SourceLocation list) {
    chain_.insert(chain_.begin(), std::move(list));
    format();
}
// DIAG-2: "FILE:LINE:COLUMN: problem; included from LIST:LINE", then the
// reason's cause, fix and note lines (advice.hpp). The lists follow the
// problem's first line, before any line it goes on over.
void ConfigurationError::format() {
    auto a = reason_;
    std::string where;
    if (!location_.file.empty()) {
        where += utf8_string(location_.file);
        if (location_.line) {
            where += ':' + std::to_string(location_.line);
            if (location_.column)
                where += ':' + std::to_string(location_.column);
        }
        where += ": ";
    }
    const auto newline = std::min(a.problem.find('\n'), a.problem.size());
    std::string lists;
    for (auto it = chain_.rbegin(); it != chain_.rend(); ++it)
        lists += "; included from " + utf8_string(it->file) +
                 (it->line ? ':' + std::to_string(it->line) : std::string()); // 0: a folder's.
    a.problem = where + a.problem.substr(0, newline) + lists + a.problem.substr(newline);
    message_ = advice_text(a);
    advise(std::move(a));
}

namespace {
struct Token {
    std::string text;
    std::size_t column;
};
// A nonblank line after comment removal.
struct Line {
    std::string text;
    std::size_t number, column; // Column of text's first byte.
    std::vector<Token> tokens;
};
bool space(char c) {
    // Classic-locale isspace; other control bytes are rejected before tokenizing.
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}
std::vector<Token> split(std::string_view text, std::size_t first_column) {
    std::vector<Token> result;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && space(text[i]))
            ++i;
        const auto start = i;
        while (i < text.size() && !space(text[i]))
            ++i;
        if (i > start)
            result.push_back({std::string(text.substr(start, i - start)), first_column + start});
    }
    return result;
}
struct Parser {
    const std::filesystem::path& source;
    SourceLocation at(std::size_t line, std::size_t column = 0) const {
        return {source, line, column};
    }
    [[noreturn]] void fail(std::size_t line, std::size_t column, Advice why,
                           const char* code = "syntax") const {
        throw ConfigurationError(code, at(line, column), std::move(why));
    }
    // `what` names the number ("the sample rate"), `range` its allowed values
    // ("a whole number from 1 to 768000").
    std::size_t integer(const Line& line, const Token& t, std::size_t limit,
                        const std::string& what, const std::string& range, int base = 10) const {
        std::string_view v(t.text);
        if (base == 16 && v.size() > 2 && v[0] == '0' && (v[1] == 'x' || v[1] == 'X'))
            v.remove_prefix(2);
        std::size_t result = 0;
        const auto [end, error] = std::from_chars(v.data(), v.data() + v.size(), result, base);
        if (error != std::errc{} || end != v.data() + v.size() || result > limit)
            fail(line.number, t.column,
                 Advice{.problem = what + " '" + t.text + "' is not valid",
                        .cause = "It must be " + range + ".",
                        .fix = "Correct it on line " + std::to_string(line.number) + "."});
        return result;
    }
    float number(const Line& line, const Token& t) const {
        // The common unsigned single-digit channels and delays are exact.
        // Keep signed tokens (especially -0) on the historical path.
        if (t.text.size() == 1 && t.text[0] >= '0' && t.text[0] <= '9')
            return static_cast<float>(t.text[0] - '0');
        // Match the historical parser's single-precision route and delay values.
        std::istringstream stream(t.text);
        stream.imbue(std::locale::classic());
        float result;
        if (!(stream >> result) || !stream.eof() || !std::isfinite(result))
            fail(line.number, t.column,
                 Advice{.problem = "'" + t.text + "' is not a number",
                        .cause =
                            "Line " + std::to_string(line.number) +
                            " holds numbers only, written with digits and a dot, such as 0.5 or 2.",
                        .fix = "Correct it, or remove the stray text."});
        return result;
    }
    std::vector<ParsedDelay> delays(const Line& line, std::size_t count, int rate) const {
        if (line.tokens.size() != count)
            fail(line.number, line.column,
                 Advice{
                     .problem = "the delay line has " + std::to_string(line.tokens.size()) +
                                (line.tokens.size() == 1 ? " value" : " values") + " for " +
                                std::to_string(count) + (count == 1 ? " channel" : " channels"),
                     .cause = "Each delay line holds one delay in milliseconds per channel, in the "
                              "order of the channel counts on the header line.",
                     .fix = "Write " + std::to_string(count) + (count == 1 ? " value" : " values") +
                            " on line " + std::to_string(line.number) + " (0 for no delay)."});
        std::vector<ParsedDelay> result;
        std::size_t total = 0;
        for (const auto& field : line.tokens) {
            const float ms = number(line, field);
            const double frames = static_cast<float>(rate) * ms / 1000.0;
            if (ms < 0 || frames > static_cast<double>(max_delay_frames)) {
                // DIAG-26: the limit in milliseconds at this rate, and a Fix
                // that suits the side the delay is out on.
                const auto most = std::to_string(static_cast<std::uint64_t>(
                                      static_cast<double>(max_delay_frames) * 1000.0 / rate)) +
                                  " ms at " + std::to_string(rate) + " Hz (" +
                                  std::to_string(max_delay_frames) + " frames)";
                const auto at = " on line " + std::to_string(line.number) + ".";
                fail(line.number, field.column,
                     Advice{.problem = "the delay " + field.text + " ms is out of range",
                            .cause =
                                "A delay must be 0 or more milliseconds and at most " + most + ".",
                            .fix = ms < 0 ? "Use 0 or a positive delay" + at
                                          : "Use a delay of at most " + most + at});
            }
            const auto truncated = static_cast<std::size_t>(frames);
            if (truncated > max_decoded_samples - total)
                fail(line.number, field.column,
                     Advice{.problem = "total delay storage exceeds the limit",
                            .cause =
                                "Convolver keeps every delayed sample in memory, and these delays "
                                "would need more than its limit of " +
                                std::to_string(max_decoded_samples) + " samples.",
                            .fix = "Use shorter delays."});
            total += truncated;
            result.push_back({field.text, ms, truncated});
        }
        return result;
    }
    std::vector<ParsedRoute> routes(const Line& line, std::size_t channels) const {
        if (line.tokens.size() > max_routes)
            fail(line.number, line.column,
                 Advice{.problem = "line " + std::to_string(line.number) + " names " +
                                   std::to_string(line.tokens.size()) + " channels",
                        .cause = "Each route line names 1 to " + std::to_string(max_routes) +
                                 " channels, numbered from 0.",
                        .fix = "Write the channel numbers this filter path uses on that line."});
        std::vector<ParsedRoute> result;
        result.reserve(line.tokens.size());
        for (const auto& field : line.tokens) {
            float integral = 0;
            float gain = std::modf(number(line, field), &integral);
            if (std::abs(integral) >= static_cast<float>(channels))
                fail(line.number, field.column,
                     Advice{.problem = "route channel out of range: " + field.text,
                            .cause =
                                "The header declares " + std::to_string(channels) +
                                (channels == 1 ? " channel" : " channels") +
                                ", numbered from 0. A route's whole part is the channel and its "
                                "fraction the gain (1.5 is channel 1 at gain 0.5).",
                            .fix = std::string("Use ") +
                                   (channels == 1
                                        ? std::string("channel 0")
                                        : "a channel from 0 to " + std::to_string(channels - 1)) +
                                   ", or raise the channel count on the header line."});
            if (gain == 0)
                gain = std::copysign(1.0f, integral);
            result.push_back({field.text, static_cast<std::size_t>(std::abs(integral)), gain});
        }
        return result;
    }
};
bool binary_byte(unsigned char c) noexcept {
    return c == 0 || (c < 32 && c != '\n' && c != '\r' && c != '\t');
}
// DIAG-22: a plug-in preset given where a filter is read, which would
// otherwise be read as a list of names (an .aupreset is XML text) or as an
// unknown binary file. Known by its content, so a list or configuration with
// any name, and a list whose first entry looks like the start of one, still
// reads (Codex's review of #538): an Apple property list, XML (with both
// <plist and </plist>) or binary, as an .aupreset is; or a binary file that
// starts "VST3", as a .vstpreset does. The name chooses the words, and lets
// a cut-short .aupreset (no </plist>) be named as one.
std::optional<Advice> plugin_preset(std::string_view text, const std::filesystem::path& source) {
    auto extension = utf8_string(source.extension());
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    auto start = text;
    if (start.starts_with("\xef\xbb\xbf"))
        start.remove_prefix(3);
    start.remove_prefix(std::min(start.find_first_not_of(" \t\r\n"), start.size()));
    const bool binary = not_configuration_text(text);
    const bool xml_start = start.starts_with("<?xml") || start.starts_with("<!DOCTYPE plist") ||
                           start.starts_with("<plist");
    // Named .aupreset, a cut-short one (no </plist>) is a preset too, by the
    // header every Apple property list has.
    const bool xml_list =
        xml_start && text.find("<plist") != std::string_view::npos &&
        (text.find("</plist>") != std::string_view::npos ||
         (extension == ".aupreset" && (text.find("<!DOCTYPE plist") != std::string_view::npos ||
                                       text.find("<plist version=") != std::string_view::npos)));
    constexpr auto made_from =
        "Choose the IR file, .cfg or configuration list the preset was made from.";
    if (xml_list || (binary && start.starts_with("bplist00")))
        return Advice{
            .problem =
                extension == ".aupreset"
                    ? "an Audio Unit preset (.aupreset), not a filter Convolver reads"
                    : "an Apple property list, as an Audio Unit preset (.aupreset) is, not a "
                      "filter Convolver reads",
            .cause = "Convolver reads a filter from an IR file, a .cfg or a configuration "
                     "list. An .aupreset holds the settings a host saved for an Audio Unit, "
                     "and only a host opens it.",
            .fix = std::string(made_from) +
                   " To use the preset, choose it in the host's preset menu; convolver-preset "
                   "converts only a .vstpreset into the other preset formats."};
    if (binary && text.starts_with("VST3"))
        return Advice{
            .problem = "a VST3 preset, not a filter (an IR file, .cfg or configuration list)",
            .cause = "Convolver's plug-in windows load a .vstpreset whose name ends in "
                     ".vstpreset, and convolver-preset converts one; everywhere else a filter "
                     "is an IR file, a .cfg or a configuration list.",
            .fix = std::string(made_from) +
                   (extension == ".vstpreset"
                        ? " To use the preset, load it in Convolver's plug-in window or "
                          "the host's preset menu."
                        : " To load the preset in a plug-in window, give it a name ending "
                          "in .vstpreset.")};
    return std::nullopt;
}
std::vector<Line> logical_lines(std::string_view text, const Parser& p) {
    if (auto preset = plugin_preset(text, p.source))
        p.fail(0, 0, std::move(*preset));
    if (text.size() > max_text_bytes)
        p.fail(0, 0,
               Advice{.problem = "the file is too large for a configuration",
                      .cause = "A configuration is a short text file of at most 1 MiB.",
                      .fix = "Check that this is the configuration and not another file."});
    for (const char c : text)
        if (binary_byte(static_cast<unsigned char>(c)))
            p.fail(
                0, 0,
                Advice{
                    .problem = "neither a configuration nor a sound file this Convolver can read",
                    .cause = "The file holds bytes that a text configuration cannot, and no sound "
                             "file format recognises it: it is binary, or a damaged sound file.",
                    .fix = "If it is a configuration, save it as plain text (UTF-8, not UTF-16 "
                           "\"Unicode\"). If it is a sound file, export it again from the "
                           "program that made it."});
    // DIAG-25: a file of no bytes at all, which any name (a .wav too)
    // reaches, is not called an empty configuration.
    if (text.empty())
        p.fail(
            0, 0,
            Advice{
                .problem = "the file is empty",
                .cause = "It holds no bytes at all, so it is neither a configuration nor a sound "
                         "file: it was not saved completely, or was cut short when it was copied.",
                .fix = "Export or save it again from the program that made it, or copy it again."});
    if (text.starts_with("\xef\xbb\xbf"))
        text.remove_prefix(3);
    std::vector<Line> result;
    std::size_t number = 0;
    while (!text.empty()) {
        ++number;
        const auto end = text.find('\n');
        auto raw = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        const auto comment = raw.find("//");
        if (comment != std::string_view::npos)
            raw = raw.substr(0, comment);
        const auto first = raw.find_first_not_of(" \t\r\n");
        if (first != std::string_view::npos) {
            const auto last = raw.find_last_not_of(" \t\r\n");
            const auto body = raw.substr(first, last - first + 1);
            result.push_back({std::string(body), number, first + 1, split(body, first + 1)});
        }
    }
    if (result.empty())
        p.fail(0, 0,
               Advice{.problem = "the configuration is empty",
                      .cause = "It holds no lines other than comments.",
                      .fix =
                          "Write the header line (sample rate, input channels, output channels, "
                          "channel mask), the two delay lines and the filter paths, as Convolver's "
                          "configuration guide describes."});
    return result;
}
// DIAG-35: a .cfg whose sample rate has a fraction, such as 48000.5, would
// be read as a configuration list (its first value is not a whole number).
// It is taken for a .cfg only when nothing else fits: a header of a decimal
// rate, two whole channel counts and a hexadecimal mask, followed by a line
// of delays.
bool decimal_rate_header(const std::vector<Line>& content) {
    const auto made_of = [](std::string_view text, std::string_view set) {
        return !text.empty() && text.find_first_not_of(set) == std::string_view::npos;
    };
    constexpr std::string_view digits = "0123456789";
    if (content.size() < 2 || content.front().tokens.size() != 4)
        return false;
    const auto& header = content.front().tokens;
    const std::string_view rate = header[0].text;
    const auto dot = rate.find('.');
    if (dot == std::string_view::npos || !made_of(rate.substr(0, dot), digits) ||
        rate.substr(dot + 1).find_first_not_of(digits) != std::string_view::npos)
        return false;
    std::string_view mask = header[3].text;
    if (mask.size() > 2 && mask[0] == '0' && (mask[1] == 'x' || mask[1] == 'X'))
        mask.remove_prefix(2);
    return made_of(header[1].text, digits) && made_of(header[2].text, digits) &&
           made_of(mask, "0123456789abcdefABCDEF") &&
           std::all_of(content[1].tokens.begin(), content[1].tokens.end(),
                       [&](const Token& t) { return made_of(t.text, "+-.0123456789"); });
}
} // namespace

bool not_configuration_text(std::string_view text) noexcept {
    return text.size() > max_text_bytes || std::ranges::any_of(text, [](char c) {
               return binary_byte(static_cast<unsigned char>(c));
           });
}

ParsedDocument parse_configuration_text(std::string_view text,
                                        const std::filesystem::path& source) {
    const Parser p{source};
    const auto content = logical_lines(text, p);
    ParsedDocument doc;
    doc.source = source;
    const auto& header = content.front().tokens;
    const auto& first = header.front().text;
    if (decimal_rate_header(content))
        p.fail(
            content.front().number, header.front().column,
            Advice{.problem = "the sample rate '" + first + "' is not a whole number",
                   .cause =
                       "The header's first value is the sample rate in Hz, and sample rates are "
                       "whole numbers: Convolver plays a filter only at its own rate, which must "
                       "match the audio's exactly.",
                   .fix = "Write the rate the filter was made for as a whole number" +
                          (first.find_first_not_of('0') < first.find('.')
                               ? ", such as " + first.substr(0, first.find('.'))
                               : std::string()) +
                          ", on line " + std::to_string(content.front().number) + "."});
    if (first.find_first_not_of("+-0123456789") != std::string::npos) {
        doc.kind = ParsedDocument::Kind::list;
        for (const auto& line : content)
            doc.entries.push_back({line.text, p.at(line.number, line.column)});
        return doc;
    }
    auto& cfg = doc.configuration;
    const auto& h = content.front();
    if (header.size() != 4)
        p.fail(h.number, h.column,
               Advice{.problem = "the header line has " + std::to_string(header.size()) +
                                 (header.size() == 1 ? " value" : " values") + ", not 4",
                      .cause =
                          "The first line holds the sample rate, input channels, output channels "
                          "and the channel mask in hexadecimal.",
                      .fix = "Write all four, such as 48000 2 2 3 (or 0 as the mask for no speaker "
                             "labels)."});
    if (content.size() >= 2) {
        // Before version 3.0 the header was followed directly by filter paths.
        const auto& second = content[1];
        std::istringstream probe(second.tokens.front().text);
        probe.imbue(std::locale::classic());
        float value = 0;
        // Only a token that reads like a file name gets the pre-3.0 hint; other
        // malformed delays fall through to the delay parser's own error.
        const auto& token = second.tokens.front().text;
        const auto dot = token.rfind('.');
        const bool file_like =
            token.find_first_of("/\\") != std::string::npos ||
            (dot != std::string::npos && dot + 1 < token.size() &&
             std::all_of(token.begin() + static_cast<std::ptrdiff_t>(dot) + 1, token.end(),
                         [](unsigned char c) { return std::isalnum(c) != 0; }) &&
             std::any_of(token.begin() + static_cast<std::ptrdiff_t>(dot) + 1, token.end(),
                         [](unsigned char c) { return std::isalpha(c) != 0; }));
        if (file_like && (!(probe >> value) || !probe.eof()))
            p.fail(
                second.number, second.column,
                Advice{.problem = "expected a line of input delays after the header, found '" +
                                  second.text + "'",
                       .cause =
                           "This looks like a configuration from before Convolver 3.0, which had "
                           "no delay lines.",
                       .fix = "Insert a line of " + header[1].text +
                              " zeros (input delays) and a line of " + header[2].text +
                              " zeros (output delays) after the header."});
    }
    if (content.size() < 3)
        p.fail(content.back().number, 0,
               Advice{.problem = "expected input and output delay lines after the header",
                      .cause =
                          "The header is followed by a line of input delays and a line of output "
                          "delays, in milliseconds, before the filter paths.",
                      .fix = "Add the two delay lines (0 for each channel with no delay)."});
    if (content.size() < 7 || (content.size() - 3) % 4) {
        const auto complete = (content.size() - 3) / 4;
        const auto& start =
            content[3 + 4 * complete < content.size() ? 3 + 4 * complete : content.size() - 1];
        p.fail(start.number, start.column,
               Advice{.problem = "filter path " + std::to_string(complete + 1) +
                                 " is incomplete (" +
                                 std::to_string(content.size() - 3 - 4 * complete) + " of 4 lines)",
                      .cause =
                          "After the header and two delay lines, each filter path has four lines: "
                          "the IR file, its channel, the input channels and the output channels.",
                      .fix = "Add the missing lines, or remove the incomplete path."});
    }
    cfg.header_line = h.number;
    const auto counts = "a whole number up to " + std::to_string(max_channel_count);
    cfg.sample_rate = static_cast<int>(
        p.integer(h, header[0], max_sample_rate, "the sample rate",
                  "a whole number of Hz up to " + std::to_string(max_sample_rate)));
    cfg.input_channels =
        p.integer(h, header[1], max_channel_count, "the input channel count", counts);
    cfg.output_channels =
        p.integer(h, header[2], max_channel_count, "the output channel count", counts);
    cfg.channel_mask = static_cast<std::uint32_t>(
        p.integer(h, header[3], 0xffffffffu, "the channel mask",
                  "a hexadecimal number of up to 8 digits, such as 3 or 0x3F (0 for none)", 16));
    if (!cfg.sample_rate || !cfg.input_channels || !cfg.output_channels)
        p.fail(h.number, h.column,
               Advice{.problem = "the header line has a zero sample rate or channel count",
                      .cause = "The sample rate and both channel counts must be at least 1.",
                      .fix = "Correct the first three numbers on line " + std::to_string(h.number) +
                             "."});
    cfg.input_delays = p.delays(content[1], cfg.input_channels, cfg.sample_rate);
    cfg.output_delays = p.delays(content[2], cfg.output_channels, cfg.sample_rate);
    if ((content.size() - 3) / 4 > max_filter_paths)
        p.fail(content[3].number, 0,
               Advice{.problem = "the configuration has too many filter paths",
                      .cause = "Convolver accepts at most " + std::to_string(max_filter_paths) +
                               " filter paths in one configuration.",
                      .fix =
                          "Combine paths that share an IR channel by listing several channels on "
                          "their route lines."});
    cfg.paths.reserve((content.size() - 3) / 4);
    for (std::size_t i = 3; i < content.size(); i += 4) {
        ParsedPath path;
        path.ir = {content[i].text, p.at(content[i].number, content[i].column)};
        const auto& channel = content[i + 1];
        if (channel.tokens.size() != 1)
            p.fail(channel.number, channel.column,
                   Advice{.problem = "the IR channel line has " +
                                     std::to_string(channel.tokens.size()) + " values, not 1",
                          .cause =
                              "The line after each IR file name gives the one channel of that file "
                              "to use, numbered from 0.",
                          .fix = "Write a single channel number on line " +
                                 std::to_string(channel.number) + "."});
        path.channel_location = p.at(channel.number, channel.tokens.front().column);
        path.ir_channel = p.integer(channel, channel.tokens.front(), 255, "the IR channel",
                                    "a whole number from 0 to 255");
        path.inputs = p.routes(content[i + 2], cfg.input_channels);
        path.outputs = p.routes(content[i + 3], cfg.output_channels);
        cfg.paths.push_back(std::move(path));
    }
    return doc;
}
std::string delay_token(std::size_t frames, int rate) {
    const double ms = static_cast<double>(frames) * 1000 / rate;
    if (frames == 0)
        return "0";
    // Rounded up, never down to the frame before. A delay of seconds can lose
    // a frame in the parser's product even so: then one step more.
    for (const int more : {0, 1})
        for (int places = 1; places <= 9; ++places) {
            const double unit = std::pow(10.0, places);
            auto text = fixed_text((std::ceil(ms * unit) + more) / unit, places);
            // As the parser works a delay's frames out.
            const auto read = static_cast<float>(decimal_value(text).value_or(-1));
            if (static_cast<std::size_t>(static_cast<float>(rate) * read / 1000.0) == frames)
                return text;
        }
    return {};
}
} // namespace convolver::detail
