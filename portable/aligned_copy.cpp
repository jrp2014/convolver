// SPDX-License-Identifier: GPL-2.0-or-later
#include "aligned_copy.hpp"
#include "advice.hpp"
#include "chosen_file.hpp"
#include "config_parse.hpp"
#include "decimal_text.hpp"
#include "file.hpp"
#include "utf8.hpp"
#include "window_model.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace convolver {
namespace {
HostOutputPlay play_at(std::span<const HostOutputPlay> plays, std::size_t c) noexcept {
    return c < plays.size() ? plays[c] : HostOutputPlay{};
}
[[noreturn]] void cannot_hold(std::size_t output, const std::string& what) {
    throw detail::AdvisedError<std::runtime_error>(
        {.problem = "a .cfg cannot hold the " + what + " of Out " + std::to_string(output + 1) +
                    " closely enough",
         .cause = "A .cfg writes a route's channel and gain as one number, and a delay in "
                  "milliseconds, both in single precision.",
         .fix = "Keep the alignment in the project instead."});
}
// `value` with the fewest decimals that `reads` accepts; empty for none.
template <class Reads> std::string shortest(double value, const Reads& reads) {
    for (int places = 1; places <= 12; ++places)
        if (auto text = detail::fixed_text(value, places); reads(text))
            return text;
    return {};
}
float as_read(const std::string& number) {
    return static_cast<float>(detail::decimal_value(number).value_or(-1));
}
// A route to `c` at `gain`, which is between -1 and 1 and not 0.
std::string route_text(std::size_t c, double gain) {
    const auto size = std::abs(gain);
    const auto wanted = static_cast<float>(static_cast<double>(c) + size);
    const std::string sign = gain < 0 ? "-" : "";
    // The whole number alone is gain 1, which is also what a gain just below
    // it rounds to; one that rounds down to it would play at full level.
    if (wanted >= static_cast<float>(c + 1))
        return sign + std::to_string(c);
    float whole = 0;
    const double held = std::modf(wanted, &whole);
    auto text = shortest(wanted, [&](const std::string& t) { return as_read(t) == wanted; });
    if (held <= 0 || std::abs(held - size) > 1e-3 * size || text.empty())
        cannot_hold(c, "trim");
    return sign + text;
}
// A delay of `frames`, which the reader cuts down to whole frames.
std::string delay_text(std::size_t c, std::size_t frames, int rate) {
    const auto read = [&](const std::string& t) {
        return static_cast<std::size_t>(static_cast<float>(rate) * as_read(t) / 1000.0);
    };
    const double ms = static_cast<double>(frames) * 1000 / rate;
    for (int places = 1; places <= 9; ++places) {
        // Rounded up, never down to the frame before.
        const double unit = std::pow(10.0, places);
        auto text = detail::fixed_text(std::ceil(ms * unit) / unit, places);
        if (read(text) == frames)
            return text;
    }
    cannot_hold(c, "delay");
}

// The tokens of the physical line `raw`, without its comment.
struct Token {
    std::size_t begin = 0, end = 0;
};
std::vector<Token> tokens_of(std::string_view raw) {
    constexpr std::string_view space = " \t\r\n";
    raw = raw.substr(0, raw.find("//"));
    std::vector<Token> tokens;
    for (auto at = raw.find_first_not_of(space); at != std::string_view::npos;) {
        const auto end = std::min(raw.find_first_of(space, at), raw.size());
        tokens.push_back({at, end});
        at = raw.find_first_not_of(space, end);
    }
    return tokens;
}
Advice no_cfg(const std::string& why) {
    return {.problem = "there is no .cfg to copy",
            .cause = why,
            .fix = "Choose the .cfg itself with Choose Filter. The settings stay with their "
                   "outputs."};
}
} // namespace

std::string aligned_text(std::string_view text, const std::filesystem::path& source,
                         std::span<const HostOutputPlay> plays) {
    const auto parsed = detail::parse_configuration_text(text, source);
    if (parsed.kind == detail::ParsedDocument::Kind::list)
        throw detail::AdvisedError<std::runtime_error>(
            no_cfg("“" + detail::utf8_string(source.filename()) +
                   "” is a configuration list, which names other files."));
    const auto& cfg = parsed.configuration;
    std::string result;
    result.reserve(text.size() + 256);
    if (constexpr std::string_view mark = "\xef\xbb\xbf"; text.starts_with(mark)) {
        result += mark;
        text.remove_prefix(mark.size());
    }
    // The lines that hold something, as parse_configuration_text() counts them:
    // the header, two lines of delays, then four for each path.
    std::size_t line = 0;
    while (!text.empty()) {
        const auto end = std::min(text.find('\n'), text.size() - 1) + 1;
        const auto raw = text.substr(0, end);
        text.remove_prefix(end);
        const auto tokens = tokens_of(raw);
        if (tokens.empty()) {
            result += raw;
            continue;
        }
        const auto at = line++;
        const bool delays = at == 2, routes = at >= 3 && (at - 3) % 4 == 3;
        std::size_t copied = 0;
        for (std::size_t i = 0; (delays || routes) && i < tokens.size(); ++i) {
            std::string now;
            if (delays) {
                if (const auto more = play_at(plays, i).delay)
                    now = delay_text(i, cfg.output_delays.at(i).frames + more, cfg.sample_rate);
            } else {
                const auto& route = cfg.paths.at((at - 3) / 4).outputs.at(i);
                if (const auto gain = play_at(plays, route.channel).gain; gain != 1)
                    now = route_text(route.channel, route.gain * gain);
            }
            if (now.empty())
                continue;
            result += raw.substr(copied, tokens[i].begin - copied);
            result += now;
            copied = tokens[i].end;
        }
        result += raw.substr(copied);
    }
    return result;
}

Advice aligned_copy_source(const HostFilter& filter, std::size_t host_outputs,
                           AlignedCopySource& source) {
    const auto& plays = filter.filter();
    if (!plays || filter.slot().kind == HostSlotHead::Kind::no_filter)
        return no_cfg("No filter is loaded.");
    const auto& from = filter.accepted();
    if (filter.list())
        return no_cfg("The filter came from a configuration list, which names other files.");
    if (from.source != HostFilterSource::file || from.path.empty())
        return no_cfg("The filter came with the project or preset, which does not say where its "
                      "file is.");
    // A .cfg is read with its IR files.
    if (from.files.size() < 2 || view::pair_or_folder(from.path))
        return no_cfg("“" + view::file_name(from.path) + "” is not a .cfg.");
    const auto outputs = plays->output_channels;
    const auto& set = filter.outputs().settings;
    const auto held = set ? set->size() : 0;
    if (!aligns(alignment_of(filter.outputs(), std::max(outputs, held), plays->sample_rate)))
        return {.problem = "there is no trim, delay or inverted polarity to write into a copy",
                .fix = "Align the speakers here first."};
    if (outputs == 1 && host_outputs > 1)
        return {.problem = "the .cfg has one output, which plays on every channel, so it cannot "
                           "hold a setting for each",
                .fix = "Choose a .cfg that names every output."};
    if (!aligns(alignment_of(filter.outputs(), outputs, plays->sample_rate)))
        return {.problem = "the settings are all for outputs that this filter does not have",
                .fix = "Choose the .cfg they are for."};
    source = {plays, from.path, filter.outputs()};
    return {};
}

std::string aligned_copy_path(const std::string& original) {
    const auto file = detail::real_owner(detail::utf8_path(original));
    // A copy of a copy: "main aligned 2", not "main aligned aligned".
    constexpr std::string_view word = " aligned";
    auto name = detail::utf8_string(file.stem());
    if (const auto end = name.find_last_not_of(" 0123456789");
        end != std::string::npos && std::string_view(name).substr(0, end + 1).ends_with(word))
        name.resize(end + 1);
    else
        name += word;
    for (int n = 1;; ++n) {
        auto numbered = name;
        if (n > 1) {
            numbered += ' ';
            numbered += std::to_string(n);
        }
        numbered += ".cfg";
        const auto next = file.parent_path() / detail::utf8_path(numbered);
        std::error_code ignored;
        if (n == 1000 || !std::filesystem::exists(next, ignored))
            return detail::utf8_string(next);
    }
}

std::string named_cfg(std::string path) {
    if (detail::utf8_path(path).extension().empty())
        path += ".cfg";
    return path;
}

Advice save_aligned_copy(const AlignedCopySource& source, const std::string& path,
                         const detail::SoundFiles& reader) try {
    const auto& filter = *source.filter;
    const auto plays = alignment_of(source.outputs, filter.output_channels, filter.sample_rate);
    const auto name = view::file_name(source.path);
    // As a file chosen on a host that is not known: as it is.
    const auto now = read_chosen_request(source.path, {}, reader);
    if (!now.state)
        return now.failure.message;
    if (!now.state->configuration ||
        configuration_identity(*now.state->configuration) != configuration_identity(filter))
        return {.problem = "“" + name + "” has changed since it was loaded",
                .cause = "The copy would not be the filter that you aligned.",
                .fix = "Reload the filter, check the alignment, then save the copy."};
    const auto original = detail::real_owner(detail::utf8_path(source.path));
    const auto text = aligned_text(detail::read_configuration_text(original), original, plays);
    // Read back before anything is written. The IR files are the same ones.
    auto copy =
        detail::configuration_graph(detail::parse_configuration_text(text, original).configuration);
    for (std::size_t p = 0; p < std::min(copy.paths.size(), filter.paths.size()); ++p)
        copy.paths[p].impulse = filter.paths[p].impulse;
    if (!is_aligned_copy(copy, filter, plays))
        return {.problem = "the copy would not play as the speakers do now",
                .cause = "The numbers of a .cfg cannot hold these settings.",
                .fix = "Keep the alignment in the project instead."};
    if (path.empty())
        return {};
    const auto to = detail::utf8_path(path);
    std::error_code ec;
    if (!std::filesystem::equivalent(to.parent_path(), original.parent_path(), ec))
        return {.problem = "the copy must be in the same folder as “" + name + "”",
                .cause = "It names its IR files by where they are from its own folder.",
                .fix = "Save it in " + detail::utf8_string(original.parent_path()) + "."};
    detail::write_new_file(to, std::as_bytes(std::span(text)));
    return {};
} catch (const std::exception& e) {
    return detail::advice_of(e);
}

Advice save_aligned_copy(HostInstance& instance, const std::optional<HostLayout>& host,
                         const std::string& path, const detail::SoundFiles& reader) {
    AlignedCopySource source;
    auto refused = [&] {
        const HostInstance::Locked lock(instance);
        return aligned_copy_source(instance.filter, host ? host->outputs : 0, source);
    }();
    if (refused.empty())
        refused = save_aligned_copy(source, path, reader);
    if (!path.empty() || !refused.empty()) {
        instance.lines.add([&] {
            return refused.empty() ? "Saved an aligned copy of " + source.path + " as " + path + "."
                                   : "No aligned copy was saved: " + detail::advice_line(refused);
        });
        instance.write_log();
    }
    return refused;
}
} // namespace convolver
