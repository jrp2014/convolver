// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "host_report.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The words for what a report and the output meters hold: single values, as
// windows and hosts' own controls show them, and the whole as Copy
// Diagnostics gives it. host_report.hpp says what a report holds.
namespace convolver {
// PLUG-44: a Latency value as hosts' own controls name it: "0 frames",
// "256 frames (5.3 ms)" at a known rate (`sample_rate` > 0), else
// "256 frames". ASCII, as VST3's parameter text is.
std::string latency_value_text(std::size_t frames, int sample_rate);
// PLUG-22: HostReport::filter_identity's text for a filter identity
// (HostFilter::filter_identity(), configuration_identity()): 16 lowercase
// hex digits. convolver-preset writes the same text into VST3 presets
// (PLUG-31), so the two must stay one function.
std::string filter_identity_text(std::uint64_t identity);
// The identity filter_identity_text() wrote: exactly 16 lowercase hex
// digits, or none for anything else (VST3's controller state, PLUG-22).
std::optional<std::uint64_t> parse_filter_identity_text(std::string_view text) noexcept;

// The report as plain text: title, status, explanation, the Audio facts
// ("Label: value note"), the settings and the reference lines.
std::string report_text(const HostReport&);

// PLUG-10: a magnitude from the output meters (HostOutputMeter; 1 is full
// scale) in decibels relative to full scale, to a tenth: "−3.2 dBFS",
// "+1.5 dBFS". Anything that rounds to 0.0 reads "0.0 dBFS"; 0 reads
// "silent".
std::string dbfs_text(float magnitude);
// PLUG-10: "14 samples over full scale", "1 sample over full scale".
std::string overs_words(std::uint64_t);
// PLUG-10: the loudest output's peak and which output it is, as the window's
// summary and Copy Diagnostics give it ("+3.5 dBFS on Out 2"); empty while
// every output is silent.
std::string loudest_words(const HostMeters&);
// EDGE-20: "Input peak 0.0 dBFS on In 2; 14 samples at full scale, so it may
// already be clipped", or that no audio came in; empty without inputs.
std::string input_words(const HostMeters&);
// PLUG-10: how long the meters measured, from their frames and rate: "0.5 s",
// "12 s", "3 min 5 s", "2 h 4 min"; empty without a rate.
std::string measured_time(const HostMeters&);
// EDGE-23: the Processing time lines (HostMeters::processing), for
// Technical details and Copy Diagnostics, each a short labelled figure
// (jrp's review of PR 697): what they cover (blocks, audio and since when),
// the average block and its share of the audio's time, the longest block and
// its share of the host's largest block's time, the blocks that took longer
// than that, a suggestion of a larger Latency when the longest took more
// than half of it, an offline render not measured, and then what the figures
// mean and cannot see. Empty without a rate or a block size.
inline constexpr const char* processing_time_label = "Processing time";
std::vector<HostReference> processing_time_lines(const HostMeters&);
// PLUG-10: the output meters as Copy Diagnostics gives them: a heading that
// says what they cover, the loudest output's peak and the samples over full
// scale, then one line for each output ("Out 2: peak −3.2 dBFS, 14 samples
// over full scale, level −10.1 dBFS when copied"), then the Processing time
// line (EDGE-23). Without meters (no
// processor plays: the host has not started the plug-in), one line saying so;
// `busy` (the Audio Unit could not read them while a load or the Latency
// work held its lock), one line saying that and to copy again.
std::string meters_text(const std::optional<HostMeters>&, bool busy = false);

// For Copy diagnostics: report_text(), the output meters (meters_text(),
// PLUG-10) and this instance's recent lines from the Convolver log
// (host_log_recent), ready to paste into a report. Reads the log file, so it
// is built only when asked for, never on the audio thread.
std::string diagnostics_text(const HostReport&, const std::string& format,
                             const std::optional<HostMeters>& meters, bool meters_busy = false);
} // namespace convolver
