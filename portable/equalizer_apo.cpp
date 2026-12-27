// SPDX-License-Identifier: GPL-2.0-or-later
#include "equalizer_apo.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <map>
#include <stdexcept>

// Equalizer APO semantics this relies on, checked against its 1.4.2 sources:
// - "Copy:" evaluates every assignment from the channels as they were before
//   the line, replaces only its targets and creates a channel for a target
//   name the device does not have (the "virtual channels" of the installer's
//   selective_delay.txt example). Created channels start silent each period.
// - It splits a sum on '+' and a term on '*', and reads a lone term as a
//   channel unless it is "0" or contains '.'. Numbers that need an exponent
//   would contain '+', so factors are written in fixed notation.
// - "Channel:" upper-cases its words; Copy does not. Created names are
//   therefore upper case, and do not start with a digit (a channel number).
// - "Convolution:" with a mono file filters each selected channel separately
//   in place, without added latency; "Delay: N samples" rounds N to an integer.
// - Include restores the including file's channel selection afterwards.
// - "If:" and "Eval:" run while the file loads, so only the chosen filter's
//   commands exist. "Channel: all" selects created channels too, and
//   "Preamp: -1000 dB" multiplies by 1e-50, which is 0 as a 32-bit float.
namespace convolver::equalizer_apo {
namespace {
// Shortest fixed-notation text that reads back as the same float, with at
// least one digit after the '.' (IO-9: std::to_chars, which needs macOS
// 13.3 or later; it ignores the locale).
std::string number(float value) {
    std::array<char, 64> buffer{};
    const auto written = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                                       std::chars_format::fixed);
    std::string text(buffer.data(), written.ptr);
    if (text.find('.') == std::string::npos)
        text += ".0";
    return text;
}
std::string term(float gain, const std::string& channel) {
    return gain == 1.0F ? channel : number(gain) + '*' + channel;
}
std::string device_channel(std::size_t index) {
    return std::to_string(index + 1);
}
std::string path_channel(std::size_t index) {
    return "CONVOLVER" + std::to_string(index + 1);
}
// Comments end at a line break, so names must not contain one: a file name
// with a newline would otherwise add commands.
std::string printable(std::string text) {
    std::ranges::replace_if(
        text, [](char ch) { return static_cast<unsigned char>(ch) < 0x20 || ch == '\x7f'; }, '?');
    return text;
}
std::string describe(const Source& s) {
    const auto& c = s.configuration;
    return printable(s.label) + ", " + std::to_string(c.sample_rate) + " Hz, " +
           std::to_string(c.input_channels) + (c.input_channels == 1 ? " input, " : " inputs, ") +
           std::to_string(c.output_channels) + (c.output_channels == 1 ? " output" : " outputs");
}
// Lines selecting channels with equal delays, then delaying them.
void delays(std::string& out, const std::vector<std::size_t>& frames, std::size_t count) {
    std::map<std::size_t, std::vector<std::size_t>> groups;
    for (std::size_t c = 0; c < count && c < frames.size(); ++c)
        if (frames[c] != 0)
            groups[frames[c]].push_back(c);
    for (const auto& [delay, channels] : groups) {
        out += "  Channel:";
        for (const auto c : channels)
            out += ' ' + device_channel(c);
        out += '\n';
        out += "  Delay: " + std::to_string(delay) + " samples\n";
    }
}
// The name of the file that holds `samples`, added to `files` when none does.
const std::string& impulse_name(std::vector<ImpulseFile>& files, int rate,
                                const std::vector<float>& samples) {
    for (const auto& f : files)
        if (f.sample_rate == rate && f.samples == samples)
            return f.name;
    files.push_back(
        {"ir-" + std::to_string(files.size() + 1) + '-' + std::to_string(rate) + "Hz.wav", rate,
         samples});
    return files.back().name;
}
void body(std::string& out, const Source& s, std::size_t number,
          std::vector<ImpulseFile>& impulses) {
    const auto& c = s.configuration;
    const auto channels = device_channels(c);
    out += "If: convolverFilter == " + std::to_string(number) + '\n';
    out += "  # Filter " + std::to_string(number) + ": " + describe(s) + '\n';
    if (std::ranges::any_of(c.input_delays, [](auto d) { return d != 0; })) {
        out += "  # Input delays\n";
        delays(out, c.input_delays, c.input_channels);
    }
    out += "  # Mix each path's input into a channel of its own\n";
    for (std::size_t k = 0; k < c.paths.size(); ++k) {
        out += "  Copy: " + path_channel(k) + '=';
        const auto& inputs = c.paths[k].inputs;
        if (inputs.empty()) {
            out += "0.0";
        } else {
            for (std::size_t r = 0; r < inputs.size(); ++r) {
                if (r)
                    out += '+';
                out += term(inputs[r].gain, device_channel(inputs[r].channel));
            }
        }
        out += '\n';
    }
    // One Convolution per distinct impulse, on every path channel that uses it.
    std::vector<std::pair<std::string, std::vector<std::size_t>>> groups;
    for (std::size_t k = 0; k < c.paths.size(); ++k) {
        const auto& name = impulse_name(impulses, c.sample_rate, c.paths[k].impulse);
        auto it = std::ranges::find_if(groups, [&](const auto& g) { return g.first == name; });
        if (it == groups.end())
            groups.push_back({name, {k}});
        else
            it->second.push_back(k);
    }
    out += "  # Filter each path\n";
    for (const auto& [name, members] : groups) {
        out += "  Channel:";
        for (const auto k : members)
            out += ' ' + path_channel(k);
        out += "\n  Convolution: " + name + '\n';
    }
    out += "  # Sum the paths into the outputs; channels without one are silent\n";
    for (std::size_t o = 0; o < channels; ++o) {
        std::string sum;
        for (std::size_t k = 0; o < c.output_channels && k < c.paths.size(); ++k)
            for (const auto& route : c.paths[k].outputs)
                if (route.channel == o) {
                    if (!sum.empty())
                        sum += '+';
                    sum += term(route.gain, path_channel(k));
                }
        out += "  Copy: " + device_channel(o) + '=' + (sum.empty() ? "0.0" : sum) + '\n';
    }
    if (std::ranges::any_of(c.output_delays, [](auto d) { return d != 0; })) {
        out += "  # Output delays\n";
        delays(out, c.output_delays, c.output_channels);
    }
    out += "  Channel: all\nEndIf:\n";
}
} // namespace

std::size_t device_channels(const Configuration& c) noexcept {
    return std::max(c.input_channels, c.output_channels);
}

Export make_export(const std::vector<Source>& sources, const std::vector<std::string>& header) {
    if (sources.empty())
        throw std::invalid_argument("equalizer_apo::make_export requires at least one filter");
    Export result;
    for (std::size_t i = 0; i < sources.size(); ++i) {
        const auto& c = sources[i].configuration;
        const auto channels = device_channels(c);
        const auto earlier = std::ranges::find_if(result.filters, [&](const Filter& f) {
            return sources[f.source].configuration.sample_rate == c.sample_rate &&
                   f.device_channels == channels;
        });
        if (earlier != result.filters.end()) {
            result.skipped.push_back(
                describe(sources[i]) + ": left out, because Equalizer APO only knows the " +
                "device's sample rate and channel count, and those also select the earlier " +
                describe(sources[earlier->source]) + ". To use this one, export it on its own.");
            continue;
        }
        result.filters.push_back({i, channels, channels});
    }
    // On a device with more channels, the largest filter at its rate that fits
    // wins, so each filter covers the device sizes up to the next larger one.
    for (auto& f : result.filters) {
        if (f.device_channels >= max_device_channels)
            continue;
        f.largest_device = max_device_channels;
        for (const auto& g : result.filters)
            if (sources[g.source].configuration.sample_rate ==
                    sources[f.source].configuration.sample_rate &&
                g.device_channels > f.device_channels)
                f.largest_device = std::min(f.largest_device, g.device_channels - 1);
    }

    auto& out = result.text;
    for (const auto& line : header)
        out += (line.empty() ? "#" : "# " + printable(line)) + '\n';
    out += "#\n"
           "# Applies the filter below with the device's sample rate and exactly\n"
           "# its channel count; otherwise the one with the most channels that the\n"
           "# device has (for a device with up to " +
           std::to_string(max_device_channels) +
           " channels), silencing the extra ones.\n"
           "# Without a match every channel is silenced rather than played\n"
           "# unfiltered. Channel 1 here is Convolver's channel 0, in Windows\n"
           "# speaker order.\n\n";
    out += "Eval: convolverFilter = 0\nEval: convolverChannels = 0\n";
    for (const bool exact : {true, false}) {
        out += exact ? "# A device with exactly the filter's channels\n"
                     : "# A device with more channels than the filter's\n";
        for (std::size_t n = 0; n < result.filters.size(); ++n) {
            const auto& f = result.filters[n];
            if (!exact && f.largest_device == f.device_channels)
                continue;
            std::string indent = "  ";
            out +=
                "If: sampleRate == " + std::to_string(sources[f.source].configuration.sample_rate) +
                '\n';
            out += "  If: outputChannelCount " + std::string(exact ? "==" : ">") + ' ' +
                   std::to_string(f.device_channels) + '\n';
            if (!exact) {
                out +=
                    "    If: outputChannelCount < " + std::to_string(f.largest_device + 1) + '\n';
                indent += "  ";
            }
            out += indent + "  If: convolverFilter == 0\n";
            out += indent + "    Eval: convolverFilter = " + std::to_string(n + 1) + '\n';
            out += indent + "    Eval: convolverChannels = " + std::to_string(f.device_channels) +
                   '\n';
            out += indent + "  EndIf:\n";
            if (!exact)
                out += "    EndIf:\n";
            out += "  EndIf:\nEndIf:\n";
        }
    }
    out += "# No filter fits this device: silence every channel (-1000 dB is far\n"
           "# below the smallest sample a 32-bit float can hold)\n"
           "If: convolverFilter == 0\n  Channel: all\n  Preamp: -1000 dB\nEndIf:\n";
    // Device channels beyond the filter's carry no filtered audio: silence them
    // rather than let them play unfiltered.
    const auto fewest =
        std::ranges::min_element(result.filters, [](const Filter& a, const Filter& b) {
            return a.device_channels < b.device_channels;
        })->device_channels;
    if (fewest < max_device_channels)
        out += "# Silence the device channels the filter does not use\n";
    for (auto channel = fewest + 1; channel <= max_device_channels; ++channel)
        out += "If: outputChannelCount > " + std::to_string(channel - 1) +
               "\n  If: convolverChannels < " + std::to_string(channel) +
               "\n    Copy: " + std::to_string(channel) + "=0.0\n  EndIf:\nEndIf:\n";
    for (std::size_t n = 0; n < result.filters.size(); ++n) {
        out += '\n';
        body(out, sources[result.filters[n].source], n + 1, result.impulses);
    }
    return result;
}
} // namespace convolver::equalizer_apo
