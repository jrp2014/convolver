// SPDX-License-Identifier: GPL-2.0-or-later
#include "inspection_cli.hpp"
#include "advice.hpp"
#include "cli_files.hpp"
#include "convolver/host.hpp"
#include "convolver/io.hpp"
#include "convolver_identities.hpp"
#include "convolver_version.hpp"
#include "decimal_text.hpp"
#include "list_selection.hpp"
#include "sound_files.hpp"
#include "true_stereo.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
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
                           for none (default 0, as rendering)
  --all-configurations     Validate every list entry (no rate/channel selectors)
  --syntax-only            Check one configuration's text; do not open IR files
  --profile P              convolver (default) or portable-paths
  --raw-filter-format F    Sample type of headerless .pcm/.raw filters (default
                           f32le; any --raw-format name)
  --warnings-as-errors     Fail when any warning is reported
  --json                   Print one JSON report (schema 1) on stdout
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
struct Usage : std::invalid_argument {
    using std::invalid_argument::invalid_argument;
};
using detail::utf8_generic_string;
using detail::utf8_path;
// An integer from `least` (1 unless stated) to `limit`.
std::size_t count(std::string_view s, std::size_t limit, const char* what, std::size_t least = 1) {
    std::size_t n = 0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), n);
    if (error != std::errc{} || end != s.data() + s.size() || n < least || n > limit)
        throw Usage(std::string(what) + " must be an integer from " + std::to_string(least) +
                    " to " + std::to_string(limit));
    return n;
}
// Shortest decimal that reads back as the same float, in the C locale.
std::string decimal(float v) {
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

// Writer for the fixed schema only: not a general JSON library.
class Json {
  public:
    // PERF-45: only looks for invalid UTF-8, writing nothing.
    explicit Json(bool check_only = false) : check_only_(check_only) {}
    std::string out;
    bool replaced_invalid_utf8 = false;
    void open(char c) {
        if (check_only_)
            return;
        separator();
        out += c;
        first_.push_back(true);
    }
    void close(char c) {
        if (check_only_)
            return;
        out += c;
        first_.pop_back();
    }
    void key(std::string_view k) {
        if (check_only_)
            return; // The schema's own keys are ASCII.
        separator();
        quoted(k);
        out += ':';
        pending_ = true;
    }
    void string(std::string_view s) {
        if (check_only_) {
            replaced_invalid_utf8 = replaced_invalid_utf8 || !detail::valid_utf8(s);
            return;
        }
        separator();
        quoted(s);
    }
    void raw(std::string_view s) {
        if (check_only_)
            return;
        separator();
        out += s;
    }
    void number(std::size_t n) {
        if (!check_only_)
            raw(std::to_string(n));
    }
    void number(float f) {
        if (!check_only_)
            raw(decimal(f));
    }
    void boolean(bool b) {
        raw(b ? "true" : "false");
    }
    void null() {
        raw("null");
    }
    template <class T> void optional(const std::optional<T>& v) {
        if (v)
            value(*v);
        else
            null();
    }
    void value(const std::string& s) {
        string(s);
    }
    void value(float f) {
        number(f);
    }
    void value(std::size_t n) {
        number(n);
    }
    void value(int n) {
        if (!check_only_)
            raw(std::to_string(n));
    }

  private:
    void separator() {
        if (pending_) {
            pending_ = false;
            return;
        }
        if (!first_.empty()) {
            if (!first_.back())
                out += ',';
            first_.back() = false;
        }
    }
    void quoted(std::string_view s) {
        out += '"';
        for (std::size_t i = 0; i < s.size();) {
            const auto c = static_cast<unsigned char>(s[i]);
            if (c < 0x80) {
                switch (c) {
                case '"':
                    out += "\\\"";
                    break;
                case '\\':
                    out += "\\\\";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                default:
                    if (c < 0x20 || c == 0x7f) {
                        char escape[8];
                        std::snprintf(escape, sizeof escape, "\\u%04x", c);
                        out += escape;
                    } else
                        out += static_cast<char>(c);
                }
                ++i;
                continue;
            }
            const auto length = utf8_length(s.substr(i));
            if (length) {
                out.append(s.substr(i, length));
                i += length;
            } else {
                out += "\\ufffd";
                replaced_invalid_utf8 = true;
                ++i;
            }
        }
        out += '"';
    }
    // Length of one well-formed UTF-8 sequence at the start of s, or zero.
    static std::size_t utf8_length(std::string_view s) {
        return detail::utf8_character_length(s);
    }
    std::vector<bool> first_;
    bool pending_ = false;
    bool check_only_ = false;
};

void position(Json& j, const SourcePosition& p) {
    j.key("file");
    if (p.file.empty())
        j.null();
    else
        j.string(utf8_generic_string(p.file));
    j.key("line");
    p.line ? j.number(p.line) : j.null();
    j.key("column");
    p.column ? j.number(p.column) : j.null();
}
void positions(Json& j, const std::vector<SourcePosition>& chain) {
    j.open('[');
    for (const auto& p : chain) {
        j.open('{');
        position(j, p);
        j.close('}');
    }
    j.close(']');
}
void routes(Json& j, const std::vector<InspectedRoute>& rs) {
    j.open('[');
    for (const auto& r : rs) {
        j.open('{');
        j.key("token");
        j.optional(r.token);
        j.key("channel");
        j.number(r.channel);
        j.key("gain");
        j.number(r.gain);
        j.close('}');
    }
    j.close(']');
}
void delays(Json& j, const std::vector<InspectedDelay>& ds) {
    j.open('[');
    for (const auto& d : ds) {
        j.open('{');
        j.key("token");
        j.optional(d.token);
        j.key("milliseconds");
        j.optional(d.milliseconds);
        j.key("frames");
        j.number(d.frames);
        j.close('}');
    }
    j.close(']');
}
void configuration(Json& j, const InspectedConfiguration& c) {
    j.open('{');
    j.key("file");
    j.string(utf8_generic_string(c.file));
    j.key("include_chain");
    positions(j, c.include_chain);
    j.key("kind");
    j.string(c.sound_file ? "sound-file" : "configuration");
    j.key("valid");
    j.boolean(c.valid);
    j.key("coefficients_verified");
    j.boolean(c.coefficients_verified);
    j.key("layout");
    j.string(c.layout.empty() ? "as-written" : c.layout);
    j.key("sample_rate");
    j.value(c.sample_rate);
    j.key("input_channels");
    j.number(c.input_channels);
    j.key("output_channels");
    j.number(c.output_channels);
    j.key("channel_mask");
    j.number(static_cast<std::size_t>(c.channel_mask));
    j.key("input_delays");
    delays(j, c.input_delays);
    j.key("output_delays");
    delays(j, c.output_delays);
    j.key("paths");
    j.open('[');
    for (const auto& p : c.paths) {
        j.open('{');
        j.key("ir");
        j.open('{');
        j.key("reference");
        j.string(p.reference);
        j.key("line");
        p.location.line ? j.number(p.location.line) : j.null();
        j.key("column");
        p.location.column ? j.number(p.location.column) : j.null();
        j.key("resolved");
        if (p.resolved.empty())
            j.null();
        else
            j.string(utf8_generic_string(p.resolved));
        j.key("channel");
        j.number(p.ir_channel);
        j.key("sample_rate");
        j.optional(p.ir_sample_rate);
        j.key("file_channels");
        j.optional(p.ir_file_channels);
        j.key("frames");
        j.optional(p.ir_frames);
        j.key("raw_format");
        if (p.raw_encoding)
            j.string(raw_encoding_name(*p.raw_encoding));
        else
            j.null();
        j.close('}');
        j.key("partitions");
        j.optional(p.partitions);
        j.key("inputs");
        routes(j, p.inputs);
        j.key("outputs");
        routes(j, p.outputs);
        j.close('}');
    }
    j.close(']');
    const auto* a = c.analysis ? &*c.analysis : nullptr;
    j.key("timing");
    j.open('{');
    j.key("latency_frames");
    a ? j.number(a->latency_frames) : j.null();
    j.key("tail_frames");
    a ? j.number(a->tail_frames) : j.null();
    j.close('}');
    j.key("resources");
    j.open('{');
    j.key("fft_frames");
    a ? j.number(a->fft_frames) : j.null();
    j.key("accounted_buffer_bytes");
    a ? j.number(a->accounted_buffer_bytes) : j.null();
    j.key("excludes");
    j.open('[');
    for (const auto* e : {"FFT plan internals", "allocator overhead", "file decoding buffers"})
        j.string(e);
    j.close(']');
    j.close('}');
    j.close('}');
}
bool has(const InspectionReport& r, DiagnosticSeverity s) {
    for (const auto& d : r.diagnostics)
        if (d.severity == s)
            return true;
    return false;
}
bool passes(const InspectionReport& r, bool warnings_as_errors) {
    return r.valid && !(warnings_as_errors && has(r, DiagnosticSeverity::warning));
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
void print_report(const InspectionReport& r, bool validate, bool warnings_as_errors) {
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
    for (const auto& c : r.configurations) {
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
    }
    out << '\n' << (ok ? "Valid" : "Invalid");
    if (r.options.syntax_only)
        out << " (syntax only; IR files not checked)";
    out << '\n';
}

Json serialize_report(const InspectionReport& r, bool validate, bool warnings_as_errors,
                      bool check_only = false) {
    Json j(check_only);
    j.open('{');
    j.key("schema_version");
    j.value(InspectionReport::schema_version);
    j.key("convolver");
    j.open('{');
    j.key("version");
    j.string(CONVOLVER_VERSION_STRING);
    j.key("fft_backend");
    j.string(fft_backend_name());
    j.key("fft_backend_version");
    j.string(fft_backend_version());
    j.key("cpu_kernels");
    j.string(cpu_kernels_name());
    j.key("sndfile_version");
    j.string(sndfile_version());
    j.close('}');
    j.key("mode");
    j.string(validate ? "validate" : "inspect");
    j.key("validation");
    j.string(r.options.syntax_only          ? "syntax-only"
             : r.options.all_configurations ? "all-configurations"
                                            : "selected");
    j.key("profile");
    j.string(profile_name(r.options.profile));
    j.key("warnings_as_errors");
    j.boolean(warnings_as_errors);
    j.key("valid");
    j.boolean(passes(r, warnings_as_errors));
    j.key("selection");
    j.open('{');
    j.key("path");
    j.string(utf8_generic_string(r.path));
    j.key("expected_sample_rate");
    r.options.expected_rate ? j.value(r.options.expected_rate) : j.null();
    j.key("expected_input_channels");
    r.options.expected_inputs ? j.number(r.options.expected_inputs) : j.null();
    j.key("expected_output_channels");
    r.options.expected_outputs ? j.number(r.options.expected_outputs) : j.null();
    j.key("block_frames");
    j.number(r.options.latency_frames);
    j.key("reason");
    j.string(r.selection_reason);
    j.key("selected");
    if (r.selected)
        j.string(utf8_generic_string(*r.selected));
    else
        j.null();
    j.key("traversal");
    j.open('[');
    for (const auto& s : r.traversal) {
        j.open('{');
        j.key("file");
        j.string(utf8_generic_string(s.file));
        j.key("include_chain");
        positions(j, s.include_chain);
        j.key("outcome");
        j.string(s.outcome);
        j.key("sample_rate");
        j.optional(s.sample_rate);
        j.key("input_channels");
        j.optional(s.input_channels);
        j.key("output_channels");
        j.optional(s.output_channels);
        j.close('}');
    }
    j.close(']');
    j.close('}');
    j.key("configurations");
    j.open('[');
    for (const auto& c : r.configurations)
        configuration(j, c);
    j.close(']');
    j.key("diagnostics");
    j.open('[');
    for (const auto& d : r.diagnostics) {
        j.open('{');
        j.key("code");
        j.string(d.code);
        j.key("severity");
        j.string(severity(d.severity));
        j.key("message");
        j.string(d.message);
        position(j, d.location);
        j.key("include_chain");
        positions(j, d.include_chain);
        j.close('}');
    }
    j.close(']');
    j.close('}');
    return j;
}

// Adds an invalid-utf8 warning to the report if any text --json would
// write is not valid UTF-8 (and would be replaced there).
void check_report_utf8(InspectionReport& r) {
    // PERF-45: every string the report would hold is checked without
    // writing the report. Include diagnostic strings in the encoding check.
    // Record the warning before deciding validity, printing stderr or
    // choosing the exit status.
    if (serialize_report(r, false, false, true).replaced_invalid_utf8)
        r.diagnostics.push_back({"invalid-utf8",
                                 DiagnosticSeverity::warning,
                                 "reported text is not valid UTF-8; invalid bytes are shown as "
                                 "U+FFFD. Use UTF-8 for file names and configuration text",
                                 {},
                                 {}});
}
// --- PipeWire filter-chain configuration (LV2-15) --------------------------------

// PipeWire's names for the WAVE_FORMAT_EXTENSIBLE speaker bits a .cfg's mask
// uses, in bit order.
constexpr std::array<std::string_view, 18> pipewire_speakers{
    "FL", "FR", "FC", "LFE", "RL",  "RR",  "FLC", "FRC", "RC",
    "SL", "SR", "TC", "TFL", "TFC", "TFR", "TRL", "TRC", "TRR"};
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
std::string joined(const std::vector<std::string>& names) {
    std::string text;
    for (const auto& name : names)
        text += (text.empty() ? "" : " ") + name;
    return text;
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
    static constexpr std::string_view hex = "0123456789abcdef";
    std::string out = "\"";
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        switch (c) {
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\b':
            out += "\\b";
            break;
        case '\t':
            out += "\\t";
            break;
        case '\f':
            out += "\\f";
            break;
        case '"':
        case '\\':
            out += '\\';
            out += c;
            break;
        default:
            if (byte < 0x20) {
                out += "\\u00";
                out += hex[byte >> 4];
                out += hex[byte & 0xf];
            } else
                out += c;
        }
    }
    return out + '"';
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
// the stereo layout, which suits system-wide playback.
const identity::Layout* pipewire_layout(std::size_t inputs, std::size_t outputs) {
    if (inputs == 1 && outputs == 1)
        inputs = outputs = 2;
    const identity::Layout* best = nullptr;
    for (const auto& layout : identity::fixed_layouts)
        if (static_cast<std::size_t>(layout.outputs) == outputs &&
            static_cast<std::size_t>(layout.inputs) >= inputs &&
            (!best || layout.inputs < best->inputs))
            best = &layout;
    return best;
}
std::string layouts_text() {
    std::string text;
    for (const auto& layout : identity::fixed_layouts)
        text += (text.empty() ? "" : ", ") + std::to_string(layout.inputs) + "->" +
                std::to_string(layout.outputs);
    return text;
}
struct PipeWireRequest {
    std::string description, target;
};
// The configuration text for the selected entry `c` of the filter at `path`.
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
           " media.class = Audio/Sink audio.position = [ " + joined(capture) + " ] }\n";
    out += "      playback.props = { node.name = " + spa_string(name + ".output") +
           " node.passive = true audio.position = [ " + joined(playback) + " ]" +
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
        check_report_utf8(report);
        print_diagnostics(report);
        const InspectedConfiguration* chosen = nullptr;
        for (const auto& c : report.configurations)
            if (report.selected && c.file == *report.selected)
                chosen = &c;
        if (!chosen && report.configurations.size() == 1)
            chosen = &report.configurations.front();
        if (!passes(report, false) || !chosen || !chosen->valid) {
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
        if (std::any_of(report.traversal.begin(), report.traversal.end(),
                        [](const SelectionStep& s) { return s.outcome == "list"; })) {
            // EDGE-1: the LV2 plug-in keeps the whole list (any entry it
            // cannot read refuses the list) and chooses its entry for the
            // layout at each start, which may not be the entry inspection
            // chose for the filter's own counts. Check the list as the
            // plug-in reads it, and label the entry it plays.
            const auto entries = detail::import_configuration_list(path, detail::libsndfile_files(),
                                                                   host_list_channels);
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
    constexpr std::array<std::pair<std::string_view, int>, 19> render_values{{
        {"--filter", 1},
        {"--input", 1},
        {"--output", 1},
        {"--fft-plan", 1},
        {"--fft-wisdom", 1},
        {"--tune-fft", 1},
        {"--block-size", 1},
        {"--gain-db", 1},
        {"--output-format", 1},
        {"--speaker-map", 1},
        {"--raw-input", 2},
        {"--raw-format", 1},
        {"--raw-filter-format", 1},
        {"--dither", 1},
        {"--dither-seed", 1},
        {"--noise-shaping", 1},
        {"--valid-bits", 1},
        {"--output-channels", 1},
        {"--fft-time-limit", 1},
    }};
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--inspect" || a == "--validate" || a == "--pipewire-config")
            return true;
        for (const auto& [option, values] : render_values)
            if (a == option)
                i += values;
    }
    return false;
}

int run_inspection(int argc, char** argv) {
    InspectionOptions options;
    std::filesystem::path path;
    bool validate = false, json = false, warnings_as_errors = false, mode = false;
    bool raw_format = false;
    bool pipewire = false;
    PipeWireRequest request;
    bool named = false;
    for (int i = 1; i < argc; ++i)
        if (std::string_view(argv[i]) == "--help" || std::string_view(argv[i]) == "-h") {
            std::cout << usage;
            return 0;
        }
    try {
        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];
            auto value = [&]() -> std::string {
                if (++i >= argc)
                    throw Usage("missing value for " + option);
                return argv[i];
            };
            if (option == "--inspect" || option == "--validate" || option == "--pipewire-config") {
                if (mode)
                    throw Usage("--inspect, --validate and --pipewire-config are mutually "
                                "exclusive");
                mode = true;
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
                    static_cast<int>(count(value(), max_sample_rate, "--sample-rate"));
            else if (option == "--input-channels")
                options.expected_inputs = count(value(), max_channel_count, "--input-channels");
            else if (option == "--output-channels")
                options.expected_outputs = count(value(), max_channel_count, "--output-channels");
            else if (option == "--block-size")
                options.latency_frames = count(value(), max_block_frames, "--block-size", 0);
            else if (option == "--all-configurations")
                options.all_configurations = true;
            else if (option == "--syntax-only")
                options.syntax_only = true;
            else if (option == "--warnings-as-errors")
                warnings_as_errors = true;
            else if (option == "--json")
                json = true;
            else if (option == "--raw-filter-format") {
                const auto name = value();
                const auto parsed = parse_raw_encoding(name);
                if (!parsed)
                    throw Usage("unsupported raw filter format: " + name +
                                " (use s16le, s24le, s32le, f32le or f64le, or the same with "
                                "be for big-endian)");
                options.raw_filter_encoding = *parsed;
                raw_format = true;
            } else if (option == "--profile") {
                const auto name = value();
                if (name == "convolver")
                    options.profile = InspectionProfile::convolver;
                else if (name == "portable-paths")
                    options.profile = InspectionProfile::portable_paths;
                else
                    throw Usage("--profile must be convolver or portable-paths");
            } else
                throw Usage(option + " is not available with --inspect or --validate");
        }
        if (options.all_configurations &&
            (options.expected_rate || options.expected_inputs || options.expected_outputs))
            throw Usage("--all-configurations cannot be combined with --sample-rate, "
                        "--input-channels or --output-channels");
        if (options.all_configurations && options.syntax_only)
            throw Usage("--all-configurations and --syntax-only are mutually exclusive");
        if (path.empty() || path == "-")
            throw Usage("--inspect, --validate and --pipewire-config need a filter: an IR file, "
                        "a .cfg or a configuration list");
        if (!pipewire && (named || !request.target.empty()))
            throw Usage("--name and --target are for --pipewire-config");
        if (pipewire &&
            (json || options.all_configurations || options.syntax_only || options.latency_frames ||
             warnings_as_errors || options.profile != InspectionProfile::convolver))
            throw Usage("--pipewire-config takes only --name, --target, --sample-rate, "
                        "--input-channels and --output-channels");
        if (pipewire && raw_format)
            throw Usage("--pipewire-config takes no --raw-filter-format: the LV2 plug-in "
                        "always reads a headerless .pcm or .raw filter as f32le");
        if (pipewire && named && request.description.empty())
            throw Usage("--name needs a name for the device");
        if (pipewire && is_stream(path))
            throw Usage("--pipewire-config needs a filter file, not a pipe: PipeWire reads the "
                        "file each time it starts the device");
    } catch (const Usage& e) {
        std::cerr << detail::cli_error("convolver", e.what()) << usage;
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
        auto report = inspect_configuration(readable_path(path), options);
        // Use the same encoding check for JSON and human-readable reports;
        // PERF-45: the JSON is written only when printed.
        check_report_utf8(report);
        print_diagnostics(report);
        if (json)
            std::cout << serialize_report(report, validate, warnings_as_errors).out << '\n';
        else
            print_report(report, validate, warnings_as_errors);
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
