// SPDX-License-Identifier: GPL-2.0-or-later
#include "inspection_cli.hpp"
#include "advice.hpp"
#include "cli_files.hpp"
#include "config_parse.hpp"
#include "convolver/inspection.hpp"
#include "convolver/io.hpp"
#include "convolver_identities.hpp"
#include "convolver_version.hpp"
#include "decimal_text.hpp"
#include "list_selection.hpp"
#include "response.hpp"
#include "sound_files.hpp"
#include "true_stereo.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <concepts>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace convolver::cli {
namespace {
constexpr auto usage = R"(Usage: convolver --inspect FILTER [options]
       convolver --validate FILTER [options]
FILTER is an IR file, a .cfg or a configuration list.
  --sample-rate HZ         Select as rendering would for this input rate
  --input-channels N       Select as rendering would for this input channel count
  --output-channels N      Select as rendering would for this output channel count
  --block-size N           Engine latency in frames for latency/tail/storage, 0
                           for none (default 0, the plug-ins' default)
  --all-configurations     Validate every list entry (no rate/channel selectors)
  --syntax-only            Check one configuration's text; do not open IR files
  --profile P              convolver (default) or portable-paths
  --raw-filter-format F    Sample type of headerless .pcm/.raw filters (default
                           f32le; any --raw-format name)
  --warnings-as-errors     Fail when any warning is reported
  --json                   Print one JSON report (schema 1) on stdout
  --response               With --inspect: also analyse what the filter does from
                           each input to each output (impulse, magnitude, phase,
                           group delay, energy decay curves, decay times and
                           routing); reads every sample and takes longer
Exit status: 0 valid, 1 invalid, unreadable or report write failed, 2 invalid usage.

       convolver --pipewire-config FILTER [--name TEXT] [--target NODE] [options]
Prints a PipeWire filter-chain configuration that adds a sound device running
the Convolver LV2 plug-in with FILTER (PipeWire 1.6.2 or later, with LV2).
  --name TEXT              The device's name in the sound settings (default:
                           Convolver and the filter's file name)
  --target NODE            Send the filtered sound to this PipeWire device (its
                           node.name) instead of the default output
  --sample-rate HZ         The rate PipeWire runs at, to choose a list's entry
                           (default 48000, PipeWire's own default)
  --input-channels N, --output-channels N
                           Choose a list's entry, as above
)";
// DIAG-56: a mistake on the command line is reported as rendering reports
// one (the problem, its cause and a fix, exit status 2), without the usage
// text, which --help prints.
using detail::bad_option;
using detail::utf8_generic_string;
using detail::utf8_path;
// The value `s` of `option`, an integer from `least` (1 unless stated) to
// `limit`; `example` is the value the fix suggests.
std::size_t count(std::string_view s, std::size_t limit, std::string_view option,
                  std::string_view example, std::size_t least = 1) {
    std::size_t n = 0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), n);
    if (error != std::errc{} || end != s.data() + s.size() || n < least || n > limit)
        bad_option(std::string(option) + " " + std::string(s) + " is not a whole number from " +
                       std::to_string(least) + " to " + std::to_string(limit),
                   {},
                   "Write a whole number in that range, such as " + std::string(option) + " " +
                       std::string(example) + ".");
    return n;
}
// Shortest decimal that reads back as the same float, in the C locale.
std::string decimal(float v) {
    // The usual route gains and delays need no decimal conversion.
    if (v == 1 || v == -1)
        return v == 1 ? "1" : "-1";
    if (v == 0)
        return std::signbit(v) ? "-0" : "0";
    // %g switches to scientific when the exponent reaches the number of
    // significant digits (so 10 is "1e+01"). Keep that choice in schema 1.
    std::array<char, 32> buffer{};
    const auto [end, error] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), v,
                                            std::chars_format::scientific);
    if (error != std::errc{})
        throw std::runtime_error("cannot format a route gain");
    const auto exponent = std::find(buffer.data(), end, 'e');
    const auto digits = static_cast<int>(
        std::count_if(buffer.data(), exponent, [](char c) { return c >= '0' && c <= '9'; }));
    auto text = detail::general_text(v, digits);
    // The rounding interval is asymmetric at a power of two. The closest
    // decimal at this precision can lie just outside it.
    if (std::strtof(text.c_str(), nullptr) != v)
        text = detail::general_text(v, digits + 1);
    return text;
}
const char* severity(DiagnosticSeverity s) {
    return s == DiagnosticSeverity::error ? "error" : "warning";
}
const char* profile_name(InspectionProfile p) {
    return p == InspectionProfile::portable_paths ? "portable-paths" : "convolver";
}

// Both formats escape quotes, backslashes and control bytes. SPA uses
// short escapes for backspace and form feed and passes DEL through.
enum class Quoting { json, spa };
bool quote(std::string& out, std::string_view text, Quoting style) {
    bool replaced = false;
    constexpr char hex[] = "0123456789abcdef";
    out += '"';
    std::size_t start = 0;
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c >= 0x20 && c != '"' && c != '\\' && (c < 0x7f || style == Quoting::spa)) {
            ++i;
            continue;
        }
        if (c >= 0x80) {
            const auto length = detail::utf8_character_length(text.substr(i));
            if (length) {
                i += length;
                continue;
            }
        }
        out.append(text.substr(start, i - start));
        start = ++i;
        if (c >= 0x80) {
            out += "\\ufffd";
            replaced = true;
        } else if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c == '\n')
            out += "\\n";
        else if (c == '\r')
            out += "\\r";
        else if (c == '\t')
            out += "\\t";
        else if (style == Quoting::spa && c == '\b')
            out += "\\b";
        else if (style == Quoting::spa && c == '\f')
            out += "\\f";
        else {
            out += "\\u00";
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    out.append(text.substr(start));
    out += '"';
    return replaced;
}

// Writer for the fixed schema only.
class Json {
  public:
    // In check-only mode, look for invalid UTF-8 without building the JSON.
    explicit Json(bool check_only = false) : check_only_(check_only) {}
    std::string out;
    bool replaced_invalid_utf8 = false;
    void open(char c) {
        if (check_only_)
            return;
        separator();
        out += c;
        comma_ = false;
    }
    void close(char c) {
        if (check_only_)
            return;
        out += c;
        comma_ = true;
    }
    void key(std::string_view k) {
        if (check_only_)
            return; // The schema's own keys are ASCII.
        separator();
        out += '"';
        out += k;
        out += "\":";
        comma_ = false;
    }
    void value(std::string_view s) {
        if (check_only_) {
            replaced_invalid_utf8 = replaced_invalid_utf8 || !detail::valid_utf8(s);
            return;
        }
        separator();
        if (quote(out, s, Quoting::json))
            replaced_invalid_utf8 = true;
    }
    void raw(std::string_view s) {
        if (check_only_)
            return;
        separator();
        out += s;
    }
    void value(std::integral auto n) {
        if (!check_only_)
            raw(std::to_string(n));
    }
    void value(float f) {
        if (!check_only_)
            raw(decimal(f));
    }
    // EDGE-2: a measurement, null when it is not finite (silence, a level of
    // minus infinity or an undefined phase).
    void number(float f) {
        if (check_only_)
            return;
        std::isfinite(f) ? raw(decimal(f)) : null();
    }
    void number(double d) {
        if (check_only_)
            return;
        if (!std::isfinite(d))
            return null();
        std::array<char, 32> buffer{};
        const auto [end, error] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), d);
        if (error != std::errc{})
            throw std::runtime_error("cannot format a measurement");
        raw(std::string_view(buffer.data(), static_cast<std::size_t>(end - buffer.data())));
    }
    void measurement(std::string_view name, auto v) {
        key(name);
        number(v);
    }
    template <class T> void array(const std::vector<T>& values) {
        open('[');
        for (const auto v : values)
            number(v);
        close(']');
    }
    template <class T> void numbers(std::string_view name, const std::vector<T>& values) {
        key(name);
        array(values);
    }
    void boolean(std::string_view name, bool b) {
        key(name);
        raw(b ? "true" : "false");
    }
    void null() {
        raw("null");
    }
    template <class T> void value(const std::optional<T>& v) {
        if (v)
            value(*v);
        else
            null();
    }

    void field(std::string_view name, const auto& v) {
        key(name);
        value(v);
    }
    // Only source coordinates and selection constraints use zero for unknown.
    void nonzero(std::string_view name, auto n) {
        key(name);
        n ? value(n) : null();
    }
    // A file's path, null for none.
    void path(std::string_view name, const std::filesystem::path& p) {
        key(name);
        p.empty() ? null() : value(utf8_generic_string(p));
    }
    void objects(std::string_view name, const auto& entries, auto write) {
        key(name);
        open('[');
        for (const auto& entry : entries) {
            open('{');
            write(*this, entry);
            close('}');
        }
        close(']');
    }

  private:
    // Only a completed value needs a comma before the next key or element.
    // Opening a container or writing a key starts a fresh value.
    void separator() {
        if (comma_)
            out += ',';
        comma_ = true;
    }
    bool comma_ = false;
    bool check_only_ = false;
};

void position(Json& j, const SourcePosition& p) {
    j.path("file", p.file);
    j.nonzero("line", p.line);
    j.nonzero("column", p.column);
}
void route(Json& j, const InspectedRoute& r) {
    j.field("token", r.token);
    j.field("channel", r.channel);
    j.field("gain", r.gain);
}
void delay(Json& j, const InspectedDelay& d) {
    j.field("token", d.token);
    j.field("milliseconds", d.milliseconds);
    j.field("frames", d.frames);
}
// EDGE-2: one configuration's response, with its paths numbered as the
// report numbers them (a filter played on each channel repeats the file's
// own paths for each channel).
struct InspectedResponse {
    FilterResponse response;
    std::vector<std::size_t> report_path; // For each analysed path.
    std::vector<std::string> path_names;  // For each analysed path.
    std::vector<ResponseSummary> summaries;
    std::vector<std::string> routing;
};
// What the analysis includes, for the text and JSON reports.
constexpr std::string_view response_scope =
    "the filter as designed, with its routing gains and delays and nothing after it";
void response(Json& j, const InspectedResponse& inspected) {
    const auto& r = inspected.response;
    j.key("response");
    j.open('{');
    j.field("includes", response_scope);
    j.field("sample_rate", r.sample_rate);
    j.key("cells");
    j.open('{');
    j.field("resolution", "1/48 octave");
    j.numbers("edges_hz", r.cell_edges_hz);
    j.close('}');
    j.field("pairs_left_out", r.pairs_left_out);
    j.key("routing");
    j.open('[');
    for (const auto& line : inspected.routing)
        j.value(line);
    j.close(']');
    j.key("pairs");
    j.open('[');
    for (std::size_t i = 0; i < r.pairs.size(); ++i) {
        const auto& p = r.pairs[i];
        const auto& words = inspected.summaries[i];
        const double rate = r.sample_rate;
        const auto at = [&](std::size_t frame) { return static_cast<double>(frame) / rate; };
        j.open('{');
        j.field("input", p.input);
        j.field("output", p.output);
        j.field("delay_frames", p.delay_frames);
        j.field("frames", p.frames);
        j.field("transform_frames", p.transform_frames);
        j.boolean("silent", p.silent);
        j.key("summary");
        j.open('{');
        j.field("impulse", words.impulse);
        j.field("frequency", words.frequency);
        j.field("phase", words.phase);
        j.field("decay", words.decay);
        j.close('}');
        j.objects("paths", p.paths, [&](Json& json, const PathResponse& path) {
            json.field("path", inspected.report_path[path.index]);
            json.measurement("gain", path.gain);
            json.key("magnitude_db");
            if (path.magnitude_db.empty())
                json.null();
            else
                json.array(path.magnitude_db);
        });
        j.key("impulse");
        j.open('{');
        if (!p.silent) {
            j.measurement("first_arrival_s", at(p.first_arrival_frame));
            j.field("first_arrival_frame", p.first_arrival_frame);
            j.field("first_arrival_polarity", p.first_arrival > 0 ? "positive" : "negative");
            j.measurement("peak_s", at(p.peak_frame));
            j.measurement("peak", p.peak);
            j.field("peak_polarity", p.peak > 0 ? "positive" : "negative");
            j.measurement("end_60_db_s", at(p.end_60_db_frame));
        }
        j.field("start_frame", p.start_frame);
        j.numbers("start", p.start);
        j.measurement("envelope_frames_per_column", p.envelope_frames_per_column);
        j.numbers("envelope_db", p.envelope_db);
        j.close('}');
        j.numbers("magnitude_db", p.magnitude_db);
        j.field("phase_window", p.phase_from_start ? "start" : "whole");
        j.numbers("phase_deg", p.phase_deg);
        j.numbers("group_delay_ms", p.group_delay_ms);
        j.key("decay");
        j.open('[');
        for (std::size_t b = 0; b < decay_bands; ++b) {
            const auto& t = p.decay[b];
            if (!t.analysed)
                continue;
            j.open('{');
            j.key("centre_hz");
            b == 0 ? j.null() : j.number(decay_band_centres_hz[b]);
            j.measurement("span_s", static_cast<double>(t.limit_frames) / rate);
            j.numbers("decay_db", p.decay_db[b]);
            j.key("range_db");
            t.range_db ? j.number(*t.range_db) : j.null();
            j.field("noise_floor", t.noise_floor == NoiseFloor::found           ? "found"
                                   : t.noise_floor == NoiseFloor::indeterminate ? "indeterminate"
                                                                                : "none");
            j.key("noise_floor_s");
            t.floor_frames ? j.number(static_cast<double>(*t.floor_frames) / rate) : j.null();
            // EDGE-27: each decay time, or why it is not given, and the
            // line that was fitted with the evidence the checks used.
            for (std::size_t m = 0; m < decay_times; ++m) {
                const auto& time = t.times[m];
                j.key(m == 0 ? "edt" : m == 1 ? "t20" : "t30");
                j.open('{');
                j.key("seconds");
                time.seconds ? j.number(*time.seconds) : j.null();
                j.key("not_given");
                if (time.issue == DecayIssue::none) {
                    j.null();
                } else {
                    j.open('{');
                    j.field("check", decay_issue_name(time.issue));
                    j.field("reason", decay_time_reason(t, m, decay_band_centres_hz[b]));
                    j.close('}');
                }
                j.key("fit");
                if (time.fit) {
                    const auto& f = *time.fit;
                    j.open('{');
                    j.measurement("seconds", f.seconds);
                    j.field("samples", f.samples);
                    j.measurement("first_db", f.first_db);
                    j.measurement("last_db", f.last_db);
                    j.measurement("largest_step_db", f.step_db);
                    j.measurement("nonlinearity_per_mille", f.nonlinearity);
                    j.measurement("end_margin_db", f.end_margin_db);
                    j.close('}');
                } else {
                    j.null();
                }
                j.close('}');
            }
            j.close('}');
        }
        j.close(']');
        j.close('}');
    }
    j.close(']');
    j.close('}');
}
using Responses = std::vector<std::optional<InspectedResponse>>;
void configuration(Json& j, const InspectedConfiguration& c,
                   const std::optional<InspectedResponse>* analysed) {
    j.field("file", utf8_generic_string(c.file));
    j.objects("include_chain", c.include_chain, position);
    j.field("kind", c.sound_file ? "sound-file" : "configuration");
    j.boolean("valid", c.valid);
    j.boolean("coefficients_verified", c.coefficients_verified);
    j.field("layout", c.layout.empty() ? "as-written" : c.layout);
    j.field("sample_rate", c.sample_rate);
    j.field("input_channels", c.input_channels);
    j.field("output_channels", c.output_channels);
    j.field("channel_mask", static_cast<std::size_t>(c.channel_mask));
    j.objects("input_delays", c.input_delays, delay);
    j.objects("output_delays", c.output_delays, delay);
    j.objects("paths", c.paths, [](Json& json, const InspectedFilterPath& p) {
        json.key("ir");
        json.open('{');
        json.field("reference", p.reference);
        json.nonzero("line", p.location.line);
        json.nonzero("column", p.location.column);
        json.path("resolved", p.resolved);
        json.field("channel", p.ir_channel);
        json.field("sample_rate", p.ir_sample_rate);
        json.field("file_channels", p.ir_file_channels);
        json.field("frames", p.ir_frames);
        json.key("raw_format");
        if (p.raw_encoding)
            json.value(raw_encoding_name(*p.raw_encoding));
        else
            json.null();
        json.close('}');
        json.field("partitions", p.partitions);
        json.objects("inputs", p.inputs, route);
        json.objects("outputs", p.outputs, route);
    });
    const auto* a = c.analysis ? &*c.analysis : nullptr;
    j.key("timing");
    j.open('{');
    j.key("latency_frames");
    a ? j.value(a->latency_frames) : j.null();
    j.key("tail_frames");
    a ? j.value(a->tail_frames) : j.null();
    j.close('}');
    j.key("resources");
    j.open('{');
    j.key("fft_frames");
    a ? j.value(a->fft_frames) : j.null();
    j.key("accounted_buffer_bytes");
    a ? j.value(a->accounted_buffer_bytes) : j.null();
    j.key("excludes");
    j.open('[');
    for (const auto* e : {"FFT plan internals", "allocator overhead", "file decoding buffers"})
        j.value(e);
    j.close(']');
    j.close('}');
    // EDGE-2: only with --response, null where the coefficients were not verified.
    if (analysed && *analysed)
        response(j, **analysed);
    else if (analysed) {
        j.key("response");
        j.null();
    }
}
bool passes(const InspectionReport& r, bool warnings_as_errors) {
    return r.valid &&
           (!warnings_as_errors || std::ranges::none_of(r.diagnostics, [](const Diagnostic& d) {
               return d.severity == DiagnosticSeverity::warning;
           }));
}
std::string location(const SourcePosition& p) {
    if (p.file.empty())
        return {};
    auto s = utf8_generic_string(p.file);
    if (p.line)
        s += ':' + std::to_string(p.line) + (p.column ? ':' + std::to_string(p.column) : "");
    return s + ": ";
}
// DIAG-2: the problem line carries the location, code and list chain; the
// message's Cause, Fix and Note lines follow it, indented (advice.hpp).
void print_diagnostics(const InspectionReport& r) {
    for (const auto& d : r.diagnostics) {
        const auto newline = d.message.find('\n');
        auto first = std::string_view(d.message).substr(0, newline);
        auto where = location(d.location);
        // DIAG-14: a message that starts with the file's name (no-match does)
        // is not given it twice: its line, if any, then the rest.
        if (const auto named = detail::utf8_string(d.location.file) + ' ';
            !d.location.file.empty() && first.starts_with(named)) {
            if (d.location.line)
                first.remove_prefix(named.size());
            else
                where.clear();
        }
        std::cerr << "convolver: " << severity(d.severity) << ": " << where << first << " ["
                  << d.code << ']';
        for (auto it = d.include_chain.rbegin(); it != d.include_chain.rend(); ++it)
            std::cerr << "; included from " << utf8_generic_string(it->file) << ':' << it->line;
        for (auto at = newline; at != std::string::npos;) {
            const auto next = d.message.find('\n', at + 1);
            std::cerr << "\n  " << d.message.substr(at + 1, next - at - 1);
            at = next;
        }
        std::cerr << '\n';
    }
}
std::string gain(float g) {
    return g == 1 ? "" : " x" + decimal(g);
}
// EDGE-2: the summaries of each pair, after the routing.
void print_response(const InspectedConfiguration& c,
                    const std::optional<InspectedResponse>& analysed) {
    auto& out = std::cout;
    if (!analysed) {
        // PERF-45: an error anywhere in the report drops every decoded filter.
        out << (c.coefficients_verified
                    ? "  response not analysed: the report has an error, so no filter is kept "
                      "for analysis\n"
                    : "  response not analysed: the coefficients were not verified\n");
        return;
    }
    out << "  response (" << response_scope << "):\n";
    for (const auto& line : analysed->routing)
        out << "    " << line << '\n';
    for (const auto& words : analysed->summaries) {
        out << "    Impulse: " << words.impulse << '\n';
        out << "    Frequency: " << words.frequency << '\n';
        out << "    Phase: " << words.phase << '\n';
        out << "    Decay: " << words.decay << '\n';
    }
}
void print_report(const InspectionReport& r, bool validate, bool warnings_as_errors,
                  const Responses* responses) {
    auto& out = std::cout;
    const bool ok = passes(r, warnings_as_errors);
    if (validate) {
        out << (ok ? "valid: " : "invalid: ") << utf8_generic_string(r.path);
        if (r.selected)
            out << " (selected " << utf8_generic_string(*r.selected) << ")";
        if (r.options.syntax_only)
            out << "; syntax only, IR files not checked";
        out << '\n';
        return;
    }
    out << "Configuration: " << utf8_generic_string(r.path) << '\n';
    out << "Selection: " << r.selection_reason;
    if (r.selected)
        out << " -> " << utf8_generic_string(*r.selected);
    out << '\n';
    for (const auto& s : r.traversal)
        if (s.outcome != "selected" && s.outcome != "validated")
            out << "  " << s.outcome << ": " << utf8_generic_string(s.file) << '\n';
    for (std::size_t index = 0; index < r.configurations.size(); ++index) {
        const auto& c = r.configurations[index];
        out << '\n' << utf8_generic_string(c.file) << (c.sound_file ? " (IR file)" : "") << '\n';
        out << "  " << c.sample_rate << " Hz, " << c.input_channels << " in, " << c.output_channels
            << " out, channel mask 0x" << std::hex << c.channel_mask << std::dec << '\n';
        if (c.layout == "each-channel")
            out << "  plays on each input channel (one input and one output)\n";
        else if (c.layout == "true-stereo")
            out << "  plays as true stereo: left to left, left to right, right to left, right "
                   "to right\n";
        auto delay_line = [&](const char* name, const std::vector<InspectedDelay>& ds) {
            bool any = false;
            for (const auto& d : ds)
                any = any || d.frames || (d.milliseconds && *d.milliseconds != 0);
            if (!any)
                return;
            out << "  " << name << " delays:";
            for (const auto& d : ds)
                out << ' ' << (d.token ? *d.token + " ms=" : "") << d.frames;
            out << " frames\n";
        };
        delay_line("input", c.input_delays);
        delay_line("output", c.output_delays);
        for (std::size_t i = 0; i < c.paths.size(); ++i) {
            const auto& p = c.paths[i];
            out << "  path " << i + 1 << ": " << p.reference << " channel " << p.ir_channel;
            if (p.ir_frames)
                out << ", " << *p.ir_frames << " frames at " << *p.ir_sample_rate << " Hz";
            if (p.raw_encoding)
                out << ", raw mono " << raw_encoding_name(*p.raw_encoding);
            if (p.partitions)
                out << ", " << *p.partitions << " partition" << (*p.partitions == 1 ? "" : "s");
            out << "\n    in:";
            for (const auto& route : p.inputs)
                out << ' ' << route.channel << gain(route.gain);
            out << "  out:";
            for (const auto& route : p.outputs)
                out << ' ' << route.channel << gain(route.gain);
            out << '\n';
        }
        if (c.analysis)
            out << "  latency " << c.analysis->latency_frames << " frames, tail "
                << c.analysis->tail_frames << " frames, FFT " << c.analysis->fft_frames
                << ", accounted buffers " << c.analysis->accounted_buffer_bytes
                << " bytes (budget includes declared padding and excludes plan internals, "
                   "allocator and "
                   "decoding)\n";
        else
            out << "  coefficients and renderability not verified\n";
        if (responses)
            print_response(c, (*responses)[index]);
    }
    out << '\n' << (ok ? "Valid" : "Invalid");
    if (r.options.syntax_only)
        out << " (syntax only; IR files not checked)";
    out << '\n';
}

Json serialize_report(const InspectionReport& r, bool validate, bool warnings_as_errors,
                      const Responses* responses, bool check_only = false) {
    Json j(check_only);
    j.open('{');
    j.field("schema_version", InspectionReport::schema_version);
    j.key("convolver");
    j.open('{');
    j.field("version", CONVOLVER_VERSION_STRING);
    j.field("fft_backend", fft_backend_name());
    j.field("fft_backend_version", fft_backend_version());
    j.field("cpu_kernels", cpu_kernels_name());
    j.field("sndfile_version", sndfile_version());
    j.close('}');
    j.field("mode", validate ? "validate" : "inspect");
    j.field("validation", r.options.syntax_only          ? "syntax-only"
                          : r.options.all_configurations ? "all-configurations"
                                                         : "selected");
    j.field("profile", profile_name(r.options.profile));
    j.boolean("warnings_as_errors", warnings_as_errors);
    j.boolean("valid", passes(r, warnings_as_errors));
    j.key("selection");
    j.open('{');
    j.field("path", utf8_generic_string(r.path));
    j.nonzero("expected_sample_rate", r.options.expected_rate);
    j.nonzero("expected_input_channels", r.options.expected_inputs);
    j.nonzero("expected_output_channels", r.options.expected_outputs);
    j.field("block_frames", r.options.latency_frames);
    j.field("reason", r.selection_reason);
    j.path("selected", r.selected.value_or(std::filesystem::path()));
    j.objects("traversal", r.traversal, [](Json& json, const SelectionStep& s) {
        json.field("file", utf8_generic_string(s.file));
        json.objects("include_chain", s.include_chain, position);
        json.field("outcome", s.outcome);
        json.field("sample_rate", s.sample_rate);
        json.field("input_channels", s.input_channels);
        json.field("output_channels", s.output_channels);
    });
    j.close('}');
    j.key("configurations");
    j.open('[');
    for (std::size_t i = 0; i < r.configurations.size(); ++i) {
        j.open('{');
        configuration(j, r.configurations[i], responses ? &(*responses)[i] : nullptr);
        j.close('}');
    }
    j.close(']');
    j.objects("diagnostics", r.diagnostics, [](Json& json, const Diagnostic& d) {
        json.field("code", d.code);
        json.field("severity", severity(d.severity));
        json.field("message", d.message);
        position(json, d.location);
        json.objects("include_chain", d.include_chain, position);
    });
    j.close('}');
    return j;
}

// Check human reports without building JSON. For JSON, the writer itself
// checks the text. Only invalid input needs a second pass to include the
// warning and apply --warnings-as-errors to the verdict.
std::string checked_report(InspectionReport& r, bool json, bool validate, bool warnings_as_errors,
                           const Responses* responses = nullptr) {
    {
        auto report = serialize_report(r, validate, warnings_as_errors, responses, !json);
        if (!report.replaced_invalid_utf8)
            return std::move(report.out);
    }
    r.diagnostics.push_back({.code = "invalid-utf8",
                             .severity = DiagnosticSeverity::warning,
                             .message =
                                 "reported text is not valid UTF-8; invalid bytes are shown as "
                                 "U+FFFD. Use UTF-8 for file names and configuration text"});
    if (!json)
        return {};
    return serialize_report(r, validate, warnings_as_errors, responses).out;
}
// EDGE-2: analyse each configuration that inspection verified, with its paths
// named and numbered as the report gives them.
Responses analyse(const InspectionReport& r, std::vector<std::optional<Configuration>>& decoded) {
    Responses out(r.configurations.size());
    for (std::size_t i = 0; i < r.configurations.size() && i < decoded.size(); ++i) {
        if (!decoded[i])
            continue;
        const auto& reported = r.configurations[i].paths;
        InspectedResponse inspected;
        inspected.response = analyse_response(*decoded[i]);
        decoded[i].reset(); // The samples are no longer needed.
        const auto analysed_paths = [&] {
            std::size_t n = 0;
            for (const auto& p : inspected.response.pairs)
                for (const auto& path : p.paths)
                    n = std::max(n, path.index + 1);
            return n;
        }();
        for (std::size_t k = 0; k < analysed_paths; ++k) {
            // Played on each channel, the file's paths repeat for each channel.
            const auto index = reported.empty() ? k : k % reported.size();
            inspected.report_path.push_back(index);
            inspected.path_names.push_back(index < reported.size()
                                               ? reported[index].reference + " channel " +
                                                     std::to_string(reported[index].ir_channel)
                                               : std::string());
        }
        inspected.summaries = response_summaries(inspected.response);
        inspected.routing = routing_summary(inspected.response, inspected.path_names);
        out[i] = std::move(inspected);
    }
    return out;
}
// --- PipeWire filter-chain configuration (LV2-15) --------------------------------

// PipeWire's names for the WAVE_FORMAT_EXTENSIBLE speaker bits a .cfg's mask
// uses, in bit order.
constexpr std::array<std::string_view, 18> pipewire_speakers{
    "FL", "FR", "FC", "LFE", "RL",  "RR",  "FLC", "FRC", "RC",
    "SL", "SR", "TC", "TFL", "TFC", "TFR", "TRL", "TRC", "TRR"};
static_assert(pipewire_speakers.size() == identity::speakers.size());
// Positions for a count where no speaker mask names them: the WAVE order,
// which ALSA's surround profiles also name (for six, FL FR FC LFE RL RR).
std::vector<std::string> default_positions(std::size_t count) {
    switch (count) {
    case 1:
        return {"MONO"};
    case 2:
        return {"FL", "FR"};
    case 4:
        return {"FL", "FR", "RL", "RR"};
    case 6:
        return {"FL", "FR", "FC", "LFE", "RL", "RR"};
    case 8:
        return {"FL", "FR", "FC", "LFE", "RL", "RR", "SL", "SR"};
    default: {
        std::vector<std::string> aux;
        for (std::size_t i = 0; i < count; ++i)
            aux.push_back("AUX" + std::to_string(i));
        return aux;
    }
    }
}
// The mask's speakers when it names exactly `count` of them, else the defaults.
std::vector<std::string> positions(std::uint32_t mask, std::size_t count) {
    std::vector<std::string> named;
    for (std::size_t bit = 0; bit < pipewire_speakers.size(); ++bit)
        if ((mask >> bit) & 1U)
            named.emplace_back(pipewire_speakers[bit]);
    if (named.size() == count && (mask >> pipewire_speakers.size()) == 0)
        return named;
    return default_positions(count);
}
// Text for a # comment line: a control character (a newline in --name,
// say) would end the comment and start configuration, so it becomes '?'.
std::string comment_text(std::string text) {
    for (auto& c : text)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f)
            c = '?';
    return text;
}
// A quoted SPA JSON string, escaped as PipeWire's spa_json_encode_string()
// does, so a control character cannot end the string or the line.
std::string spa_string(std::string_view text) {
    std::string out;
    quote(out, text, Quoting::spa);
    return out;
}
// A node name: letters, digits and underscores.
std::string node_name(std::string_view stem) {
    std::string name = "convolver";
    std::string part;
    for (const char c : stem) {
        const bool plain =
            (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        part += plain ? static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c) : '_';
    }
    while (!part.empty() && part.back() == '_')
        part.pop_back();
    return part.empty() ? name : name + "_" + part;
}
// The LV2 layout that plays a filter with these counts: the same outputs and
// the fewest inputs at or above the filter's, as the plug-in reads the first
// ones (docs/use/plugins.md#channels). A mono filter plays on each channel of
// the stereo layout, which suits system-wide playback. A discrete layout comes
// before an Ambisonic one (LV2-16), which plays the filter alike.
const identity::Layout* pipewire_layout(std::size_t inputs, std::size_t outputs) {
    if (inputs == 1 && outputs == 1)
        inputs = outputs = 2;
    const auto rank = [](const identity::Layout& layout) {
        return std::pair{layout.input != identity::Meaning::discrete, layout.inputs};
    };
    const identity::Layout* best = nullptr;
    for (const auto& layout : identity::fixed_layouts)
        if (std::cmp_equal(layout.outputs, outputs) &&
            std::cmp_greater_equal(layout.inputs, inputs) && (!best || rank(layout) < rank(*best)))
            best = &layout;
    return best;
}
std::string layouts_text() {
    std::string text;
    for (const auto& layout : identity::fixed_layouts)
        text += (text.empty() ? "" : ", ") + std::to_string(layout.inputs) + "->" +
                std::to_string(layout.outputs) +
                (layout.input == identity::Meaning::ambisonic ? " Ambisonic" : "");
    return text;
}
struct PipeWireRequest {
    std::string description, target;
};
// The configuration text for the filter at `path`, played by `layout`.
std::string pipewire_text(const std::filesystem::path& path, const identity::Layout& layout,
                          std::uint32_t mask, const PipeWireRequest& request, bool named) {
    const auto inputs = static_cast<std::size_t>(layout.inputs);
    const auto outputs = static_cast<std::size_t>(layout.outputs);
    const auto capture = default_positions(inputs);
    const auto playback = positions(mask, outputs);
    // The node's name follows --name when given, else the filter's file name.
    const auto name = node_name(named ? request.description : utf8_generic_string(path.stem()));
    const std::string uri = std::string(identity::lv2_base_uri) + std::string(layout.id);
    std::string out;
    out += "# Convolver as a PipeWire sound device (written by convolver --pipewire-config).\n";
    out += "# Needs PipeWire 1.6.2 or later with its LV2 support, and Convolver's LV2\n";
    out += "# bundle in ~/.lv2. Filter: " + comment_text(utf8_generic_string(path)) + "\n";
    out += "# Outputs in the filter's order:";
    for (std::size_t i = 0; i < outputs; ++i)
        out += " " + std::to_string(i + 1) + "=" + playback[i];
    out += "\n# Save in ~/.config/pipewire/pipewire.conf.d/ with a name ending .conf, then run\n";
    out += "#   systemctl --user restart pipewire\n";
    out += "# and choose " + comment_text(request.description) + " as the output.\n";
    out += "# See https://jrp2014.github.io/convolver/pipewire/\n";
    out += "context.modules = [\n";
    out += "  { name = libpipewire-module-filter-chain\n";
    out += "    flags = [ nofail ]\n";
    out += "    args = {\n";
    out += "      node.description = " + spa_string(request.description) + "\n";
    out += "      filter.graph = {\n";
    out += "        nodes = [\n";
    out += "          { type = lv2  name = convolver\n";
    out += "            plugin = " + spa_string(uri) + "\n";
    out += "            config = {\n";
    out += "              " + spa_string(std::string(identity::lv2_base_uri) + "filter") + " = " +
           spa_string(utf8_generic_string(path)) + "\n";
    out += "            }\n";
    out += "          }\n";
    out += "        ]\n";
    out += "      }\n";
    out += "      capture.props = { node.name = " + spa_string(name) +
           " media.class = Audio/Sink audio.position = [ " + detail::joined(capture, " ") +
           " ] }\n";
    out += "      playback.props = { node.name = " + spa_string(name + ".output") +
           " node.passive = true audio.position = [ " + detail::joined(playback, " ") + " ]" +
           (request.target.empty() ? "" : " target.object = " + spa_string(request.target)) +
           " }\n";
    out += "    }\n";
    out += "  }\n";
    out += "]\n";
    return out;
}
// --pipewire-config: inspect as --validate does for the rate PipeWire runs
// at, choose the layout that plays the selection, and print the
// configuration on stdout; diagnostics go to stderr.
int print_pipewire_config(const std::filesystem::path& named, InspectionOptions options,
                          PipeWireRequest request) {
    const bool given_name = !request.description.empty();
    try {
        if (!options.expected_rate)
            options.expected_rate = 48000;
        std::error_code ec;
        const auto path = std::filesystem::absolute(named, ec).lexically_normal();
        if (ec)
            throw std::runtime_error("cannot make " + detail::utf8_string(named) +
                                     " an absolute path" + detail::system_detail(ec));
        auto report = inspect_configuration(path, options);
        checked_report(report, false, false, false);
        print_diagnostics(report);
        const InspectedConfiguration* chosen = nullptr;
        for (const auto& c : report.configurations)
            if (report.selected && c.file == *report.selected)
                chosen = &c;
        if (!chosen && report.configurations.size() == 1)
            chosen = &report.configurations.front();
        if (!report.valid || !chosen || !chosen->valid) {
            std::cerr << detail::cli_error(
                "convolver", detail::utf8_string(path) + " cannot be played at " +
                                 std::to_string(options.expected_rate) +
                                 " Hz; no configuration written\nFix the problems above, or give "
                                 "--sample-rate for the rate PipeWire runs at.");
            return 1;
        }
        const auto* layout = pipewire_layout(chosen->input_channels, chosen->output_channels);
        if (!layout) {
            std::cerr << detail::cli_error(
                "convolver",
                detail::utf8_string(path) + " has " + std::to_string(chosen->input_channels) +
                    " inputs and " + std::to_string(chosen->output_channels) +
                    " outputs, which no Convolver LV2 plug-in plays; no configuration "
                    "written\nThe LV2 plug-ins have " +
                    layouts_text() +
                    " channels (inputs->outputs). Use a filter with one of those output "
                    "counts.");
            return 1;
        }
        auto mask = chosen->channel_mask;
        std::string played_text = detail::utf8_string(path.filename());
        if (std::ranges::any_of(report.traversal,
                                [](const SelectionStep& s) { return s.outcome == "list"; })) {
            // EDGE-1: the LV2 plug-in keeps the whole list (any entry it
            // cannot read refuses the list) and chooses its entry for the
            // layout at each start, which may not be the entry inspection
            // chose for the filter's own counts. Check the list as the
            // plug-in reads it, and label the entry it plays.
            const auto entries = detail::import_configuration_list(path, detail::libsndfile_files(),
                                                                   identity::max_fixed_channels);
            std::vector<detail::ListCandidate> candidates;
            for (const auto& e : entries) {
                const bool as_file = e.sound_file && detail::read_as_is(e.filter);
                candidates.push_back({e.filter.sample_rate, e.filter.input_channels,
                                      e.filter.output_channels, as_file, as_file && e.ambisonic});
            }
            const auto pick = detail::pick_entry(candidates, options.expected_rate,
                                                 static_cast<std::size_t>(layout->inputs),
                                                 static_cast<std::size_t>(layout->outputs));
            const auto entry_text = [](const std::filesystem::path& file, std::size_t in,
                                       std::size_t out) {
                return detail::utf8_string(file) + " (" + std::to_string(in) + "->" +
                       std::to_string(out) + ")";
            };
            std::error_code same_error;
            const bool same = pick && std::filesystem::equivalent(entries[pick->index].path,
                                                                  chosen->file, same_error);
            if (!pick || (!same && (options.expected_inputs || options.expected_outputs))) {
                std::cerr << detail::cli_error(
                    "convolver",
                    detail::utf8_string(path) + ": the Convolver LV2 plug-in for " +
                        std::to_string(layout->inputs) + "->" + std::to_string(layout->outputs) +
                        " at " + std::to_string(options.expected_rate) + " Hz plays " +
                        (pick ? "the entry " +
                                    entry_text(entries[pick->index].path,
                                               entries[pick->index].filter.input_channels,
                                               entries[pick->index].filter.output_channels)
                              : std::string("no entry of the list")) +
                        ", not " +
                        entry_text(chosen->file, chosen->input_channels, chosen->output_channels) +
                        "; no configuration written\nThe plug-in chooses a list's entry for its "
                        "own "
                        "rate and channel counts: the first with exactly those, else the first "
                        "with its outputs and the most inputs below its own, else the first a "
                        "mono or true-stereo routing plays. Name the entry's .cfg instead of "
                        "the list, or put it in a list of its own.");
                return 1;
            }
            const auto& played = entries[pick->index];
            mask = played.filter.channel_mask;
            played_text = entry_text(played.path, played.filter.input_channels,
                                     played.filter.output_channels);
        }
        if (request.description.empty())
            request.description = "Convolver: " + utf8_generic_string(path.filename());
        if (!detail::valid_utf8(request.description) || !detail::valid_utf8(request.target))
            throw std::invalid_argument("--name and --target must be UTF-8 text");
        std::cout << pipewire_text(path, *layout, mask, request, given_name);
        std::cout.flush();
        if (!std::cout)
            throw std::runtime_error("cannot write the configuration to standard output");
        std::cerr << detail::cli_message(
            "convolver", "note",
            "the device runs " + std::string(identity::lv2_base_uri) + std::string(layout->id) +
                " with " + played_text + " at " + std::to_string(options.expected_rate) +
                " Hz; PipeWire reads the filter file each time it starts the device");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << detail::cli_error("convolver", e.what());
        return 1;
    }
}
} // namespace

bool is_inspection(int argc, char** argv) {
    // Skip the values of render options, so a file named "--validate" stays a file.
    constexpr std::string_view single_value[] = {
        "--filter",          "--input",         "--output",        "--fft-plan",
        "--fft-wisdom",      "--tune-fft",      "--block-size",    "--gain-db",
        "--output-format",   "--speaker-map",   "--raw-format",    "--raw-filter-format",
        "--dither",          "--dither-seed",   "--noise-shaping", "--valid-bits",
        "--output-channels", "--fft-time-limit"};
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--inspect" || a == "--validate" || a == "--pipewire-config")
            return true;
        if (a == "--raw-input")
            i += 2;
        else if (std::ranges::find(single_value, a) != std::end(single_value))
            ++i;
    }
    return false;
}

int run_inspection(int argc, char** argv) {
    InspectionOptions options;
    std::filesystem::path path;
    bool validate = false, json = false, warnings_as_errors = false, mode = false;
    bool raw_format = false;
    bool pipewire = false, analyse_responses = false;
    PipeWireRequest request;
    bool named = false;
    for (int i = 1; i < argc; ++i)
        if (std::string_view(argv[i]) == "--help" || std::string_view(argv[i]) == "-h") {
            std::cout << usage;
            return 0;
        }
    try {
        const auto is_mode = [](std::string_view a) {
            return a == "--inspect" || a == "--validate" || a == "--pipewire-config";
        };
        // The mode's option, and the option that took one as its value.
        std::string mode_option, taker, taken;
        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];
            auto value = [&]() -> std::string {
                if (++i >= argc)
                    bad_option(option + " needs a value", "It is the last argument.",
                               "Write its value after it; convolver --inspect --help lists each "
                               "option.");
                if (is_mode(argv[i]) && !is_mode(option)) {
                    taker = option;
                    taken = argv[i];
                }
                return argv[i];
            };
            if (is_mode(option)) {
                if (mode)
                    bad_option(option == mode_option
                                   ? option + " is given twice"
                                   : mode_option + " and " + option + " cannot be used together",
                               "One command inspects, validates or writes a PipeWire "
                               "configuration for one filter.",
                               "Run convolver once for each.");
                if (i + 1 >= argc)
                    bad_option(option + " needs a filter", "It is the last argument.",
                               "Name an IR file, a .cfg or a configuration list after it, such "
                               "as convolver " +
                                   option + " room.cfg.");
                mode = true;
                mode_option = option;
                validate = option == "--validate";
                pipewire = option == "--pipewire-config";
                path = utf8_path(value());
            } else if (option == "--name") {
                request.description = value();
                named = true;
            } else if (option == "--target")
                request.target = value();
            else if (option == "--sample-rate")
                options.expected_rate =
                    static_cast<int>(count(value(), max_sample_rate, option, "48000"));
            else if (option == "--input-channels")
                options.expected_inputs = count(value(), max_channel_count, option, "2");
            else if (option == "--output-channels")
                options.expected_outputs = count(value(), max_channel_count, option, "2");
            else if (option == "--block-size")
                options.latency_frames = count(value(), max_block_frames, option, "512", 0);
            else if (option == "--all-configurations")
                options.all_configurations = true;
            else if (option == "--syntax-only")
                options.syntax_only = true;
            else if (option == "--warnings-as-errors")
                warnings_as_errors = true;
            else if (option == "--json")
                json = true;
            else if (option == "--response")
                analyse_responses = true;
            else if (option == "--raw-filter-format") {
                const auto name = value();
                const auto parsed = parse_raw_encoding(name);
                if (!parsed)
                    bad_option("unsupported raw filter format: " + name, {},
                               "Use s16le, s24le, s32le, f32le or f64le, or the same with be for "
                               "big-endian.");
                options.raw_filter_encoding = *parsed;
                raw_format = true;
            } else if (option == "--profile") {
                const auto name = value();
                if (name == "convolver")
                    options.profile = InspectionProfile::convolver;
                else if (name == "portable-paths")
                    options.profile = InspectionProfile::portable_paths;
                else
                    bad_option("--profile " + name + " is not a profile", {},
                               "Use --profile convolver (the default) or --profile "
                               "portable-paths.");
            } else if (option.empty() || option.front() != '-')
                bad_option("unexpected argument: " + option,
                           "The filter is named once, after --inspect, --validate or "
                           "--pipewire-config, and every other argument is an option or an "
                           "option's value.",
                           "Leave it out, or put quotes round a name that has spaces.");
            else
                bad_option(option + " is not an option of --inspect, --validate or "
                                    "--pipewire-config",
                           {},
                           "Leave it out, or check its spelling; convolver --inspect --help "
                           "lists the options.");
        }
        // is_inspection() found a mode's option that the loop did not: an
        // option before it (--name or --target) took it as its value.
        if (!mode && !taker.empty())
            bad_option(taker + " took " + taken + " as its value",
                       "An option that takes a value uses the argument after it.",
                       "Write the value of " + taker + " after it, and then " + taken +
                           " and the filter.");
        if (!mode)
            bad_option("--inspect, --validate and --pipewire-config need a filter", {},
                       "Name an IR file, a .cfg or a configuration list after the one you use.");
        if (options.all_configurations &&
            (options.expected_rate || options.expected_inputs || options.expected_outputs))
            bad_option("--all-configurations cannot be used with --sample-rate, "
                       "--input-channels or --output-channels",
                       "Those choose one entry of a configuration list, and "
                       "--all-configurations checks every entry.",
                       "Leave out one or the other.");
        if (options.all_configurations && options.syntax_only)
            bad_option("--all-configurations and --syntax-only cannot be used together",
                       "--syntax-only checks the text of one configuration, and "
                       "--all-configurations checks every entry of a list.",
                       "Leave out one of them.");
        if (path.empty())
            bad_option(mode_option + " needs a filter", "The name given is empty.",
                       "Name an IR file, a .cfg or a configuration list.");
        if (path == "-")
            bad_option(mode_option + " cannot read the filter from standard input ('-')",
                       "The filter is read by its name, and a configuration more than once.",
                       "Save the filter to a file and name that file.");
        if (!pipewire && (named || !request.target.empty()))
            bad_option(
                std::string(named ? "--name" : "--target") + " cannot be used with " + mode_option,
                "It is an option of --pipewire-config.", "Leave it out, or use --pipewire-config.");
        if (pipewire)
            if (const char* extra = json                         ? "--json"
                                    : options.all_configurations ? "--all-configurations"
                                    : options.syntax_only        ? "--syntax-only"
                                    : options.latency_frames     ? "--block-size"
                                    : warnings_as_errors         ? "--warnings-as-errors"
                                    : options.profile != InspectionProfile::convolver ? "--profile"
                                                                                      : nullptr)
                bad_option(std::string(extra) + " cannot be used with --pipewire-config",
                           "--pipewire-config prints a configuration for PipeWire, not a report "
                           "on the filter.",
                           "Use only --name, --target, --sample-rate, --input-channels and "
                           "--output-channels with it.");
        if (analyse_responses && (validate || pipewire))
            bad_option("--response cannot be used with " + mode_option,
                       "It adds what the filter does to the report --inspect prints.",
                       "Use --inspect, as in convolver --inspect FILTER --response.");
        if (analyse_responses && options.syntax_only)
            bad_option("--response and --syntax-only cannot be used together",
                       "--response reads the IR files, which --syntax-only does not open.",
                       "Leave out one of them.");
        if (pipewire && raw_format)
            bad_option("--raw-filter-format cannot be used with --pipewire-config",
                       "The LV2 plug-in, which PipeWire runs, always reads a headerless .pcm or "
                       ".raw filter as f32le.",
                       "Leave it out; save samples of another type as a WAV file.");
        if (pipewire && named && request.description.empty())
            bad_option("--name needs a name for the device", "The name given is empty.",
                       "Write the name after it, such as --name \"Room correction\", or leave "
                       "--name out for the default name.");
        if (pipewire && is_stream(path))
            bad_option("--pipewire-config needs a filter file, not a pipe",
                       "PipeWire reads the file each time it starts the device.",
                       "Save the filter to a file and name that file.");
    } catch (const detail::UsageError& e) {
        std::cerr << detail::cli_error("convolver", e.what());
        return 2;
    }
    // IO-17: inspection opens a filter more than once (to tell a sound file
    // from a configuration, then to read it), so a pipe works only for an IR
    // file read once; when it fails, say that the pipe may be the reason.
    const auto pipe_note = [&] {
        if (is_stream(path))
            std::cerr << detail::cli_message(
                "convolver", "note",
                detail::utf8_string(path) +
                    " is a pipe, which --inspect and --validate can read only for a WAV or AIFF "
                    "IR file that needs no default routing\nSave the filter to a file and inspect "
                    "that, or render with it: rendering reads a filter from a pipe whole first.");
    };
    if (pipewire)
        return print_pipewire_config(path, options, request);
    try {
        // EDGE-2: --response keeps the filters inspection decoded, so plain
        // inspection decodes, holds and transforms nothing more than before.
        std::vector<std::optional<Configuration>> decoded;
        auto report = analyse_responses ? detail::inspect_configuration(readable_path(path),
                                                                        options, {}, &decoded)
                                        : inspect_configuration(readable_path(path), options);
        std::optional<Responses> responses;
        if (analyse_responses)
            responses = analyse(report, decoded);
        const auto* analysed = responses ? &*responses : nullptr;
        const auto encoded = checked_report(report, json, validate, warnings_as_errors, analysed);
        print_diagnostics(report);
        if (json)
            std::cout << encoded << '\n';
        else
            print_report(report, validate, warnings_as_errors, analysed);
        if (passes(report, warnings_as_errors))
            return 0;
        pipe_note();
        return 1;
    } catch (const std::exception& e) {
        std::cerr << detail::cli_error("convolver", e.what());
        pipe_note();
        return 1;
    }
}
} // namespace convolver::cli
