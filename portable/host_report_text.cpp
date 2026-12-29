// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_report_text.hpp"
#include "decimal_text.hpp"
#include "host_log.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>

namespace convolver {
std::string latency_value_text(std::size_t frames, int sample_rate) {
    auto text = std::to_string(frames) + " frames";
    if (frames > 0 && sample_rate > 0)
        text += " (" + detail::fixed_text(1000.0 * static_cast<double>(frames) / sample_rate, 1) +
                " ms)";
    return text;
}

std::string filter_identity_text(std::uint64_t identity) {
    char text[17] = {};
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(identity));
    return text;
}

std::optional<std::uint64_t> parse_filter_identity_text(std::string_view text) noexcept {
    if (text.size() != 16)
        return std::nullopt;
    std::uint64_t value = 0;
    for (const char ch : text) {
        const int digit = ch >= '0' && ch <= '9'   ? ch - '0'
                          : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10
                                                   : -1;
        if (digit < 0)
            return std::nullopt;
        value = value << 4 | static_cast<std::uint64_t>(digit);
    }
    return value;
}

namespace {
// "48000 Hz (the filter's rate too)", "48000 Hz; the filter is for 44100 Hz".
std::string fact_text(const HostFact& f) {
    if (f.note.empty())
        return f.value;
    return f.value + (f.problem ? "; " : " ") + f.note;
}
} // namespace

std::string report_text(const HostReport& r) {
    // DIAG-26: a status line that starts with the status word ("Bypassed: the
    // input plays unfiltered.") is not given the word twice; an empty
    // explanation adds no blank lines; the filter's note has its own line.
    const auto& line = r.status.text;
    auto text = "Convolver diagnostics\n" + r.title + "\nStatus: " +
                (line.starts_with(r.status_name) ? line : r.status_name + ". " + line) + "\n" +
                (r.explanation.empty() ? "" : "\n" + r.explanation + "\n") +
                "\nFilter: " + r.filter_name + "\n" +
                (r.filter_refused.empty() ? "" : "Filter note: " + r.filter_note() + "\n");
    // The filter's own values, as the window shows them under its name.
    if (!r.filter_rate.empty())
        text += "Filter values: " + r.filter_rate + ", " + r.filter_channels + ", " +
                r.filter_length + " (" + r.filter_taps + ")" +
                (r.filter_speakers.empty() ? "" : ", " + r.filter_speakers) + "\n";
    for (const auto& f : r.audio)
        text += f.label + ": " + fact_text(f) + "\n";
    text += "Settings: " + r.settings + "\n";
    for (const auto& [label, value] : r.reference)
        text += label + ": " + value + "\n";
    return text;
}

std::string dbfs_text(float magnitude) {
    if (!(magnitude > 0))
        return "silent";
    const double db = 20 * std::log10(static_cast<double>(magnitude));
    if (std::abs(db) < 0.05)
        return "0.0 dBFS";
    return detail::signed_text(detail::fixed_text(db, 1, true) + " dBFS");
}

namespace {
// measured_time()'s words for `frames` at `rate` (> 0).
std::string audio_time(std::uint64_t frames, int rate) {
    // At most a year, so the rounding below cannot overflow.
    const double seconds = std::min(static_cast<double>(frames) / rate, 366.0 * 24 * 3600);
    if (std::round(seconds * 10) < 100) // Not "10.0 s" for 9.95 s.
        return detail::fixed_text(seconds, 1) + " s";
    const auto whole = static_cast<std::uint64_t>(std::llround(seconds));
    if (whole < 60)
        return std::to_string(whole) + " s";
    if (whole < 3600)
        return std::to_string(whole / 60) + " min " + std::to_string(whole % 60) + " s";
    return std::to_string(whole / 3600) + " h " + std::to_string(whole / 60 % 60) + " min";
}

// EDGE-23: a time in milliseconds, to a microsecond below 0.1 ms.
std::string milliseconds_text(double ns) {
    const double ms = ns / 1e6;
    return detail::fixed_text(ms, ms < 0.0995 ? 3 : 2) + " ms";
}
// A share as a percentage, to a tenth below 10%.
std::string percent_text(double share) {
    const double percent = share * 100;
    return detail::fixed_text(percent, percent < 9.95 ? 1 : 0) + "%";
}
std::string blocks_words(std::uint64_t n) {
    return std::to_string(n) + (n == 1 ? " block" : " blocks");
}
} // namespace

std::string measured_time(const HostMeters& m) {
    if (m.sample_rate <= 0)
        return {};
    return audio_time(m.frames, m.sample_rate);
}

std::vector<HostReference> processing_time_lines(const HostMeters& m) {
    const auto& p = m.processing;
    if (m.sample_rate <= 0 || !p.block) // No processor has said its block size.
        return {};
    const double allowed_ns = static_cast<double>(p.block) * 1e9 / m.sample_rate;
    const auto allowed = milliseconds_text(allowed_ns);
    std::vector<HostReference> lines;
    const std::string since = "since the host last started the plug-in, a filter was loaded or "
                              "Clear Peaks was pressed";
    if (!p.calls) {
        lines.emplace_back(processing_time_label, "no real-time blocks measured " + since);
    } else {
        const double audio_ns = static_cast<double>(p.frames) * 1e9 / m.sample_rate;
        const double longest = static_cast<double>(p.longest);
        lines.emplace_back(processing_time_label, blocks_words(p.calls) + ", " +
                                                      audio_time(p.frames, m.sample_rate) +
                                                      " of audio, " + since);
        auto average =
            milliseconds_text(static_cast<double>(p.nanoseconds) / static_cast<double>(p.calls));
        if (audio_ns > 0)
            average += " (" + percent_text(static_cast<double>(p.nanoseconds) / audio_ns) +
                       " of the audio's time)";
        lines.emplace_back("Average block", average);
        lines.emplace_back("Longest block", milliseconds_text(longest) + " (" +
                                                percent_text(longest / allowed_ns) + " of " +
                                                allowed + ", the host's largest block)");
        lines.emplace_back("Blocks over " + allowed,
                           p.overruns
                               ? std::to_string(p.overruns) + " of " + std::to_string(p.calls)
                               : std::string("none"));
        if (longest > allowed_ns / 2)
            lines.emplace_back("Suggestion", "the longest block took more than half of " + allowed +
                                                 ": a larger Latency uses less processor time "
                                                 "per block.");
    }
    if (p.offline)
        lines.emplace_back("Offline render",
                           "not measured: it runs at whatever speed the host chooses.");
    // jrp's design of 12 December 2026, said plainly, and what the largest
    // block means (jrp's review of PR 697).
    lines.emplace_back(
        "About these figures",
        "Convolver's own processing time, measured by the clock, so it includes any time the "
        "system took the processor away; the host, other plug-ins and the audio device can still "
        "cause dropouts. The average percentage uses the duration of the audio processed. "
        "The longest block and the overrun count use the host's largest block (" +
            std::to_string(p.block) + " frames, " + allowed +
            "). Many hosts send smaller blocks, which allow less time each.");
    return lines;
}

std::string overs_words(std::uint64_t overs) {
    return std::to_string(overs) + (overs == 1 ? " sample" : " samples") + " over full scale";
}

std::string input_words(const HostMeters& m) {
    const auto loudest = std::ranges::max_element(m.inputs, {}, &HostInputMeter::peak);
    if (loudest == m.inputs.end())
        return {};
    if (loudest->peak == 0)
        return "Input: no audio";
    auto text = "Input peak " + dbfs_text(loudest->peak) + " on In " +
                std::to_string(loudest - m.inputs.begin() + 1);
    std::uint64_t full = 0;
    for (const auto& i : m.inputs)
        full += i.full;
    if (!full)
        return text;
    text += "; " + std::to_string(full) + (full == 1 ? " sample" : " samples");
    return text + (loudest->peak > 1 ? " at or over full scale"
                                     : " at full scale, so it may already be clipped");
}

std::string loudest_words(const HostMeters& m) {
    const auto loudest = m.loudest();
    if (m.outputs.empty() || m.outputs[loudest].peak == 0)
        return {};
    return dbfs_text(m.outputs[loudest].peak) + " on Out " + std::to_string(loudest + 1);
}

std::string meters_text(const std::optional<HostMeters>& meters, bool busy) {
    if (busy)
        return "Output meters: not read, as a filter was loading or the Latency was changing "
               "when this was copied. Copy again once it has finished.\n";
    if (!meters)
        return "Output meters: none, as the host has not started the plug-in.\n";
    const auto& m = *meters;
    // "Clear Peaks": the window's button (view::words::clear_peaks).
    const auto time = measured_time(m); // Empty without a rate.
    auto text = "Output meters, since the host last started the plug-in, a filter was loaded or "
                "Clear Peaks was pressed" +
                (time.empty() ? std::string() : " (" + time + " of audio)") + ":\n";
    if (const auto when = plays_in_words(m.waiting, m.sample_rate); !when.empty())
        text += "The filter loaded last " + when + "; what played before goes on until then\n";
    const auto loudest = loudest_words(m);
    if (m.hidden)
        text += "Hidden during a blind comparison; click Reveal, then copy again\n";
    else
        text += "Peak: " + (loudest.empty() ? std::string("silent on every output") : loudest) +
                "; " + overs_words(m.total_overs()) + "\n";
    for (std::size_t c = 0; c < m.outputs.size(); ++c) {
        const auto& o = m.outputs[c];
        text += "Out " + std::to_string(c + 1) + ": ";
        if (o.peak == 0) {
            text += "no audio\n";
            continue;
        }
        text += "peak " + dbfs_text(o.peak);
        if (o.overs)
            text += ", " + overs_words(o.overs);
        text += ", level " + (o.level > 0 ? dbfs_text(o.level) : std::string("silent")) +
                " when copied\n";
    }
    if (const auto input = input_words(m); !input.empty()) // EDGE-20.
        text += input + "\n";
    for (const auto& [label, value] : processing_time_lines(m)) // EDGE-23.
        text += label + ": " + value + "\n";
    return text;
}

std::string diagnostics_text(const HostReport& r, const std::string& format,
                             const std::optional<HostMeters>& meters, bool meters_busy) {
    auto text = report_text(r) + meters_text(meters, meters_busy) +
                "\nRecent Convolver log lines for " + format + ":\n";
    const auto recent = host_log_recent(format);
    return text + (recent.empty() ? "(none found)\n" : recent);
}
} // namespace convolver
