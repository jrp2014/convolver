// SPDX-License-Identifier: GPL-2.0-or-later
#include "presets.hpp"
#include "advice.hpp"
#include "bounded_read.hpp"
#include "bytes.hpp"
#include "file.hpp"
#include "host_report_text.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace convolver::presets {
namespace {
using detail::append_le32;
using detail::append_le64;
using detail::read_le64;
constexpr std::size_t vst3_header_bytes = 48; // 'VST3', version, class ID, list offset
constexpr std::string_view base64_digits =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void append(std::vector<std::byte>& out, std::string_view text) {
    for (char c : text)
        out.push_back(static_cast<std::byte>(c));
}
bool equal_text(std::span<const std::byte> bytes, std::string_view text) {
    return bytes.size() >= text.size() &&
           std::equal(text.begin(), text.end(), bytes.begin(),
                      [](char c, std::byte b) { return static_cast<std::byte>(c) == b; });
}
char upper(char c) {
    return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

// Keep the preset formats' existing restriction on Unicode noncharacters in names.
bool valid_preset_text(std::string_view text) {
    while (!text.empty()) {
        const auto length = detail::utf8_character_length(text);
        if (!length)
            return false;
        if (length >= 3) {
            // Noncharacters start at U+FDD0, so shorter sequences cannot contain one.
            std::uint32_t code =
                static_cast<unsigned char>(text.front()) & (length == 3 ? 0x0f : 0x07);
            for (std::size_t i = 1; i < length; ++i)
                code = (code << 6) | (static_cast<unsigned char>(text[i]) & 0x3f);
            if ((code >= 0xfdd0 && code <= 0xfdef) || (code & 0xfffe) == 0xfffe)
                return false;
        }
        text.remove_prefix(length);
    }
    return true;
}

// Preset names appear in XML and Turtle; both escape the few special characters
// below. Control characters have no portable spelling in XML 1.0, so they are
// refused rather than dropped.
std::string xml_text(std::string_view text) {
    std::string out;
    for (char c : text) {
        if (c == '&')
            out += "&amp;";
        else if (c == '<')
            out += "&lt;";
        else if (c == '>')
            out += "&gt;";
        else
            out.push_back(c);
    }
    return out;
}
std::string turtle_string(std::string_view text) {
    std::string out = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\')
            out.push_back('\\');
        out.push_back(c);
    }
    return out + '"';
}

std::string channels_text(std::size_t inputs, std::size_t outputs) {
    return std::to_string(inputs) + (inputs == 1 ? " input and " : " inputs and ") +
           std::to_string(outputs) + (outputs == 1 ? " output" : " outputs");
}

std::string lv2_layout_list() {
    std::string list;
    for (const auto& layout : identity::fixed_layouts) {
        if (!list.empty())
            list += ", ";
        list += std::to_string(layout.inputs) + "->" + std::to_string(layout.outputs);
        if (layout.input == identity::Meaning::ambisonic)
            list += " Ambisonic";
    }
    return list;
}
} // namespace

std::string_view format_name(Format format) {
    switch (format) {
    case Format::vst3:
        return "VST3";
    case Format::au:
        return "AU";
    case Format::lv2:
        return "LV2";
    }
    return "?";
}

std::optional<Format> format_for(const std::filesystem::path& path) {
    const auto lower = detail::ascii_lower(detail::utf8_string(path.extension()));
    if (lower == ".vstpreset")
        return Format::vst3;
    if (lower == ".aupreset")
        return Format::au;
    if (lower == ".lv2")
        return Format::lv2;
    return std::nullopt;
}

std::string lv2_state_uri() {
    return std::string(identity::lv2_base_uri) + std::string(lv2_state_suffix);
}

std::string vst3_class_id() {
    constexpr std::string_view hex = "0123456789ABCDEF";
    std::string text;
    for (auto word : identity::vst3_processor_class_id)
        for (int shift = 28; shift >= 0; shift -= 4)
            text.push_back(hex[(word >> shift) & 15]);
    return text;
}

namespace {
bool storable_filter_name(std::string_view file_name) {
    return !file_name.empty() && file_name.size() <= max_filter_name_bytes &&
           valid_preset_text(file_name);
}
// The filter name a .vstpreset keeps, for a filter whose identity is
// `identity` (empty: no filter, so no name).
vst3::ControllerState filter_name(std::string identity, std::string_view file_name) {
    if (identity.empty() || !storable_filter_name(file_name))
        return {};
    return {std::string(file_name), std::move(identity)};
}
// What `state` holds: its filter, its list or, EDGE-4, the filter or list that
// plays of a bank; neither for an empty one.
struct Held {
    const Configuration* filter;
    const HostList* list;
};
Held held(const HostState& state) {
    if (state.bank)
        for (const auto& s : state.bank->slots)
            if (s.letter == state.bank->playing)
                return {s.filter.get(), s.list.get()};
    return {state.configuration ? &*state.configuration : nullptr, state.list.get()};
}
// The filter whose channels the LV2 plug-in for `state` has, which never
// change: one that every other plays beside, as a mono one does on each.
const Configuration* lv2_filter(const HostState& state) {
    if (!state.bank)
        return held(state).filter;
    const auto& slots = state.bank->slots;
    for (const auto& s : slots)
        if (s.filter && std::ranges::all_of(slots, [&](const HostSlot& other) {
                if (other.list)
                    return false;
                if (!other.filter)
                    return true;
                return suits_host(*other.filter, {s.filter->sample_rate, s.filter->input_channels,
                                                  s.filter->output_channels});
            }))
            return s.filter.get();
    return nullptr;
}
std::string filter_identity(const HostState& state) {
    const auto [filter, list] = held(state);
    if (list) // EDGE-1: the name belongs to the list, whichever entry plays.
        return filter_identity_text(list_identity(*list));
    return filter ? filter_identity_text(configuration_identity(*filter)) : std::string();
}
} // namespace

std::optional<HostSlot> comparison_slot(HostState&& state, std::string_view file_name) {
    HostSlot slot;
    if (state.bank && state.bank->slots.size() == 1) {
        // Removing all but one filter can leave it in its original slot.
        // Keep its filter, name and source without the old slot settings.
        const auto& kept = state.bank->slots.front();
        if (!kept.filter && !kept.list)
            return std::nullopt;
        slot.filter = kept.filter;
        slot.list = kept.list;
        slot.name = kept.name;
        if (file_name.empty())
            file_name = kept.source;
    } else if (state.configuration) {
        slot.filter = std::make_shared<const Configuration>(std::move(*state.configuration));
    } else if (state.list) {
        slot.list = std::move(state.list);
    } else {
        return std::nullopt;
    }
    if (slot.list)
        slot.kind = HostSlotHead::Kind::list;
    // A name the slot itself had is the user's, not a preset's.
    if (!state.preset_name.empty()) {
        slot.name = std::move(state.preset_name);
        slot.preset_name = true;
    }
    slot.source = slot_source_name(file_name);
    return slot;
}

vst3::ControllerState vst3_filter_name(const HostState& state, std::string_view file_name) {
    // The identity reads the whole filter, so only for a name it can keep.
    if (!storable_filter_name(file_name))
        return {};
    return filter_name(filter_identity(state), file_name);
}

namespace {
std::vector<std::byte> vst3_file(std::span<const std::byte> encoded,
                                 const vst3::ControllerState& name) {
    // Steinberg's documented layout (public.sdk/source/vst/vstpresetfile.h): a
    // header, the chunk data, then the chunk list. savePreset with a component
    // stream, and a controller stream when there is a name, writes exactly
    // these bytes.
    // PERF-36: the component state (its length, then the encoded state) goes
    // straight into the file's buffer to avoid a second whole-filter copy.
    const std::size_t component = 4 + encoded.size();
    const auto controller = name.name.empty() || name.identity.empty()
                                ? std::string()
                                : vst3::encode_controller_state(name);
    const auto list = vst3_header_bytes + component + controller.size();
    std::vector<std::byte> out;
    out.reserve(list + 48);
    append(out, "VST3");
    append_le32(out, 1);
    append(out, vst3_class_id());
    append_le64(out, list);
    append_le32(out, static_cast<std::uint32_t>(encoded.size()));
    out.insert(out.end(), encoded.begin(), encoded.end());
    append(out, controller);
    append(out, "List");
    append_le32(out, controller.empty() ? 1 : 2);
    append(out, "Comp");
    append_le64(out, vst3_header_bytes);
    append_le64(out, component);
    if (!controller.empty()) {
        append(out, "Cont");
        append_le64(out, vst3_header_bytes + component);
        append_le64(out, controller.size());
    }
    return out;
}
} // namespace

std::vector<std::byte> vst3_preset(const HostState& state, const vst3::ControllerState& name) {
    return vst3_file(encode_host_state(state), name);
}

namespace {
// DIAG-29: what is wrong with a .vstpreset, in the user's words, after the
// file's name.
const std::string damaged = "it is a damaged VST3 preset: ";
constexpr auto past_the_end = "its saved data runs past the end of the file";
// The first chunk `id` ("Comp" or "Cont") in a .vstpreset's chunk list, or
// none. A missing list, or a chunk outside the file, is refused, and so
// (ROBUST-21) is a list inside the header, which only a damaged file has.
// As the VST3 SDK reads it (PresetFile::readChunkList), the list ends at
// the last whole entry, whatever count it gives, and the version is not
// checked.
std::optional<std::span<const std::byte>> vst3_chunk(std::span<const std::byte> bytes,
                                                     std::string_view id) {
    const auto at = read_le64(bytes.subspan(40));
    // Used only once checked to lie within the file, so it fits
    // std::size_t on a 32-bit system too.
    const auto list = static_cast<std::size_t>(at);
    if (at < vst3_header_bytes || at > bytes.size() - 8 || !equal_text(bytes.subspan(list), "List"))
        throw std::invalid_argument(damaged + "the list of what it holds is missing");
    auto entries = bytes.subspan(list + 4);
    const auto count = detail::read_le32(entries);
    entries = entries.subspan(4);
    for (std::uint32_t i = 0; i < count && entries.size() >= 20;
         ++i, entries = entries.subspan(20)) {
        if (!equal_text(entries, id))
            continue;
        const auto offset = read_le64(entries.subspan(4));
        const auto size = read_le64(entries.subspan(12));
        if (offset > bytes.size() || size > bytes.size() - offset)
            throw std::invalid_argument(damaged + past_the_end);
        // Within the file, so within std::size_t on a 32-bit system too.
        return bytes.subspan(static_cast<std::size_t>(offset), static_cast<std::size_t>(size));
    }
    return std::nullopt;
}
void check_vst3_header(std::span<const std::byte> bytes) {
    if (bytes.size() < vst3_header_bytes || !equal_text(bytes, "VST3"))
        throw std::invalid_argument("it is not a VST3 preset: it does not start as one does");
    std::string class_id;
    for (auto b : bytes.subspan(8, 32)) {
        const auto c = upper(static_cast<char>(b));
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F')) {
            class_id.push_back(c);
        } else { // Not a class ID: show the byte, never copy it into a message.
            constexpr std::string_view hex = "0123456789ABCDEF";
            const auto v = std::to_integer<unsigned>(b);
            class_id += std::string("\\x") + hex[v >> 4] + hex[v & 15];
        }
    }
    if (class_id != vst3_class_id())
        throw std::invalid_argument("this VST3 preset belongs to another plug-in (class ID " +
                                    class_id + "), not Convolver (" + vst3_class_id() + ")");
}
HostState read_vst3_component(std::span<const std::byte> bytes) {
    const auto chunk = vst3_chunk(bytes, "Comp");
    if (!chunk)
        throw std::invalid_argument("it is a VST3 preset with no saved plug-in data");
    if (chunk->size() < 4)
        throw std::invalid_argument(damaged + past_the_end);
    // As the plug-in reads it (vst3::read_state): a length, then the state;
    // anything after the state in the chunk is ignored.
    const auto length = detail::read_le32(*chunk);
    if (length < 12 || length > max_host_state_bytes || length > chunk->size() - 4)
        throw std::invalid_argument(damaged + "the size it records for its data is not one "
                                              "Convolver writes");
    return decode_host_state(chunk->subspan(4, length));
}

} // namespace

HostState read_vst3_preset(std::span<const std::byte> bytes) {
    check_vst3_header(bytes);
    return read_vst3_component(bytes);
}

vst3::ControllerState read_vst3_filter_name(std::span<const std::byte> bytes) {
    if (bytes.size() < vst3_header_bytes)
        return {};
    try {
        const auto chunk = vst3_chunk(bytes, "Cont");
        if (!chunk)
            return {};
        return vst3::decode_controller_state(
            std::string_view(reinterpret_cast<const char*>(chunk->data()), chunk->size()));
    } catch (const std::invalid_argument&) {
        return {}; // A damaged list or chunk: no name, as the plug-in reads it.
    }
}

namespace {
detail::AdvisedError<std::runtime_error> too_large_preset(const std::string& name) {
    return detail::AdvisedError<std::runtime_error>(
        {.problem = name + " is too large to be a Convolver preset",
         .cause = "A .vstpreset that Convolver saves holds at most " +
                  std::to_string(max_host_state_bytes / (1024 * 1024)) +
                  " MiB of filter, and this file is larger, so it holds something else.",
         .fix =
             "Choose a .vstpreset that a VST3 host saved from Convolver or that convolver-preset "
             "made, or choose the filter itself (an IR file, .cfg or configuration list)."});
}
} // namespace

Vst3PresetFile read_vst3_preset_file(const std::filesystem::path& path) {
    namespace fs = std::filesystem;
    const auto name = detail::utf8_string(path);
    std::error_code error;
    const auto size = fs::file_size(path, error);
    const bool sized = !error;
    if (sized && size > max_vst3_preset_file_bytes)
        throw too_large_preset(name);
    // PERF-41: before opening it, as each platform's library opens and reads
    // a folder differently (found by the independent review).
    if (fs::is_directory(path, error))
        throw detail::AdvisedError<std::runtime_error>(
            {.problem = "cannot read " + name,
             .cause = "It is a folder, not a preset file.",
             .fix = "Choose the .vstpreset file itself."});
    std::error_code read_error;
    const auto file = detail::open_input_file(path, read_error);
    if (!file) {
        auto failure = detail::open_failure(path, read_error); // ROBUST-14, AU-22
        throw detail::AdvisedError<std::runtime_error>(
            {.problem = "cannot open " + name,
             .cause = failure ? std::move(failure->cause) : "There is no file at that path.",
             .fix = failure ? std::move(failure->fix)
                            : "Check the name and folder (letter case counts on Linux and on "
                              "case-sensitive macOS volumes)."});
    }
    // Reject a foreign regular file before allocating its payload. A
    // pipe has no trustworthy size, so keep the bounded read and report
    // an oversized input before interpreting any of its bytes (PERF-41).
    std::string text;
    if (sized) {
        text = detail::bounded_read(file.get(), read_error, vst3_header_bytes - 1);
        if (!read_error)
            check_vst3_header(std::as_bytes(std::span(text)));
    }
    if (!read_error && !std::feof(file.get())) {
        const auto chunk = sized ? static_cast<std::size_t>(size) + 1 : std::size_t{64 * 1024};
        text = detail::bounded_read(file.get(), read_error, max_vst3_preset_file_bytes, chunk,
                                    nullptr, true, std::move(text));
    }
    if (read_error)
        throw detail::AdvisedError<std::runtime_error>(
            {.problem = "cannot read " + name,
             .cause = "Reading the file failed part-way through" +
                      detail::system_detail(read_error) + ".",
             .fix = "Check the disk or network share it is on, then try again."});
    if (text.size() > max_vst3_preset_file_bytes)
        throw too_large_preset(name);
    const std::span bytes(reinterpret_cast<const std::byte*>(text.data()), text.size());
    if (!sized)
        check_vst3_header(bytes);
    Vst3PresetFile result{read_vst3_component(bytes), {}};
    // The name is kept only while it still names this filter, as the plug-in
    // shows it.
    const auto kept = read_vst3_filter_name(bytes);
    if (!kept.identity.empty() &&
        vst3_filter_name(result.state, kept.name).identity == kept.identity)
        result.filter_name = kept.name;
    return result;
}

namespace {
// PERF-41: base64 appended to `out`, which the caller has reserved, with
// `before` and `after` around every `line` digits when `line` is not 0, so a
// wrapped document needs no copy of the digits.
void append_base64(std::string& out, std::span<const std::byte> data, std::size_t line = 0,
                   std::string_view before = {}, std::string_view after = {}) {
    std::size_t column = 0;
    const auto digit = [&](char c) {
        if (line && column == 0)
            out += before;
        out.push_back(c);
        if (line && ++column == line) {
            out += after;
            column = 0;
        }
    };
    std::size_t i = 0;
    for (; i + 3 <= data.size(); i += 3) {
        const auto v = std::to_integer<std::uint32_t>(data[i]) << 16 |
                       std::to_integer<std::uint32_t>(data[i + 1]) << 8 |
                       std::to_integer<std::uint32_t>(data[i + 2]);
        for (int shift = 18; shift >= 0; shift -= 6)
            digit(base64_digits[(v >> shift) & 63]);
    }
    if (const auto left = data.size() - i) {
        auto v = std::to_integer<std::uint32_t>(data[i]) << 16;
        if (left == 2)
            v |= std::to_integer<std::uint32_t>(data[i + 1]) << 8;
        digit(base64_digits[(v >> 18) & 63]);
        digit(base64_digits[(v >> 12) & 63]);
        digit(left == 2 ? base64_digits[(v >> 6) & 63] : '=');
        digit('=');
    }
    if (line && column)
        out += after;
}
std::size_t base64_size(std::size_t bytes) noexcept {
    return (bytes + 2) / 3 * 4;
}
} // namespace

std::string base64(std::span<const std::byte> data) {
    std::string out;
    out.reserve(base64_size(data.size()));
    append_base64(out, data);
    return out;
}

namespace {
std::string au_text(std::span<const std::byte> encoded, std::string_view name,
                    std::string_view filter_file_name) {
    const bool named = storable_filter_name(filter_file_name) &&
                       std::ranges::none_of(filter_file_name, [](char c) {
                           // VST3-31: DEL too, as every other name check here.
                           return static_cast<unsigned char>(c) < 0x20 || c == 0x7F;
                       });
    auto code = [](std::string_view four) {
        return std::to_string(static_cast<std::int32_t>(identity::four_char(four)));
    };
    // PERF-41: one string, reserved for the wrapped data, which goes
    // straight into it: lines of 68 digits, each a tab before and a newline
    // after.
    const auto digits = base64_size(encoded.size());
    std::string out;
    out.reserve(digits + (digits + 67) / 68 * 2 + 1024 + name.size() * 6 +
                (named ? filter_file_name.size() * 6 : 0));
    // Keys in the order Core Foundation writes them (sorted). The standard
    // keys match AUBase::SaveState for an AU without parameters.
    out += "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
           "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
           "<plist version=\"1.0\">\n"
           "<dict>\n";
    if (named) {
        out += "\t<key>";
        out += au_filter_name_key;
        out += "</key>\n\t<string>";
        out += xml_text(filter_file_name);
        out += "</string>\n";
    }
    out += "\t<key>";
    out += au_state_key;
    out += "</key>\n"
           "\t<data>\n";
    append_base64(out, encoded, 68, "\t", "\n");
    out += "\t</data>\n"
           "\t<key>data</key>\n"
           "\t<data>\n"
           "\t</data>\n"
           "\t<key>manufacturer</key>\n"
           "\t<integer>";
    out += code(identity::au_manufacturer);
    out += "</integer>\n"
           "\t<key>name</key>\n"
           "\t<string>";
    out += xml_text(name);
    out += "</string>\n"
           "\t<key>subtype</key>\n"
           "\t<integer>";
    out += code(identity::au_subtype);
    out += "</integer>\n"
           "\t<key>type</key>\n"
           "\t<integer>";
    out += code(identity::au_type);
    out += "</integer>\n"
           "\t<key>version</key>\n"
           "\t<integer>0</integer>\n"
           "</dict>\n"
           "</plist>\n";
    return out;
}
} // namespace

std::string au_preset(const HostState& state, std::string_view name,
                      std::string_view filter_file_name) {
    return au_text(encode_host_state(state), name, filter_file_name);
}

// A discrete layout with these counts, else an Ambisonic one (LV2-16): the
// two play a filter alike and differ only in what they tell the host.
const identity::Layout* lv2_layout(std::size_t inputs, std::size_t outputs) {
    const identity::Layout* found = nullptr;
    for (const auto& layout : identity::fixed_layouts)
        if (std::cmp_equal(layout.inputs, inputs) && std::cmp_equal(layout.outputs, outputs) &&
            (!found || (found->input != identity::Meaning::discrete &&
                        layout.input == identity::Meaning::discrete)))
            found = &layout;
    return found;
}

namespace {
// After check_writable(Format::lv2, ...), which finds that `layout` exists.
Lv2Preset lv2_text(const identity::Layout& layout, std::span<const std::byte> encoded,
                   std::string_view name) {
    Lv2Preset preset;
    preset.plugin_uri = std::string(identity::lv2_base_uri) + std::string(layout.id);
    // The forms lilv writes when it saves a preset: the manifest names the
    // preset and its plug-in; the preset file holds the label and state.
    preset.manifest = "@prefix lv2: <http://lv2plug.in/ns/lv2core#> .\n"
                      "@prefix pset: <http://lv2plug.in/ns/ext/presets#> .\n"
                      "@prefix rdfs: <http://www.w3.org/2000/01/rdf-schema#> .\n"
                      "\n"
                      "<preset.ttl>\n"
                      "\ta pset:Preset ;\n"
                      "\tlv2:appliesTo <" +
                      preset.plugin_uri +
                      "> ;\n"
                      "\trdfs:seeAlso <preset.ttl> .\n";
    // PERF-41: reserved for the state's digits, which go straight into it.
    const auto label = turtle_string(name);
    auto& text = preset.preset;
    text.reserve(base64_size(encoded.size()) + 512 + preset.plugin_uri.size() + label.size());
    text += "@prefix lv2: <http://lv2plug.in/ns/lv2core#> .\n"
            "@prefix pset: <http://lv2plug.in/ns/ext/presets#> .\n"
            "@prefix rdfs: <http://www.w3.org/2000/01/rdf-schema#> .\n"
            "@prefix state: <http://lv2plug.in/ns/ext/state#> .\n"
            "@prefix xsd: <http://www.w3.org/2001/XMLSchema#> .\n"
            "\n"
            "<>\n"
            "\ta pset:Preset ;\n"
            "\tlv2:appliesTo <";
    text += preset.plugin_uri;
    text += "> ;\n"
            "\trdfs:label ";
    text += label;
    text += " ;\n"
            "\tstate:state [\n"
            "\t\t<";
    text += lv2_state_uri();
    text += "> \"";
    append_base64(text, encoded);
    text += "\"^^xsd:base64Binary\n"
            "\t] .\n";
    return preset;
}
} // namespace

Lv2Preset lv2_preset(const HostState& state, std::string_view name) {
    check_writable(Format::lv2, state, name);
    const auto& c = *lv2_filter(state);
    return lv2_text(*lv2_layout(c.input_channels, c.output_channels), encode_host_state(state),
                    name);
}

void check_listed_name(Format format, std::string_view name) {
    // AU and LV2 presets also store `name` outside the filter's state, where
    // hosts list them by it, so it must be one XML and Turtle can hold. A
    // .vstpreset is listed by its file name, and keeps the name only in the
    // state (HostState::preset_name, which convolver-preset fills). Its
    // filter's name (PLUG-31) is left out, never refused, when it cannot be
    // stored.
    if (format != Format::vst3) {
        if (name.empty())
            throw detail::AdvisedError<std::invalid_argument>(
                {.problem = "the preset name is empty",
                 .cause = "AU and LV2 presets store a name, which hosts show in "
                          "their preset menus.",
                 .fix = "Give one with --name."});
        if (!valid_preset_text(name))
            throw detail::AdvisedError<std::invalid_argument>(
                {.problem = "the preset name (by default the file name) cannot be stored",
                 .cause =
                     "It is not valid Unicode text, or holds characters that AU and LV2 presets "
                     "cannot store.",
                 .fix = "Give a plain name with --name."});
        if (std::ranges::any_of(
                name, [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == 0x7F; }))
            throw detail::AdvisedError<std::invalid_argument>(
                {.problem =
                     "the preset name (by default the file name) contains control characters",
                 .cause = "AU and LV2 presets cannot store tabs, line breaks or other control "
                          "characters in a name.",
                 .fix = "Give a plain name with --name."});
    }
}

namespace {
// Whether presets in this format can hold a filter, or a list kept whole.
void check_filter(Format format, const Configuration* filter, const HostList* list) {
    // EDGE-1: a list kept whole (a .vstpreset or AU preset a plug-in saved
    // from a list). Each LV2 plug-in has fixed channel counts and the
    // entries' differ, so which plug-in it is for would be a guess.
    if (list && format == Format::lv2)
        throw detail::AdvisedError<std::invalid_argument>(
            {.problem = "this preset holds a configuration list, so it cannot become an LV2 preset",
             .cause = "Each LV2 preset belongs to the LV2 plug-in for its channel counts, "
                      "which never change, and the list's entries have different counts, so "
                      "the plug-in it is for cannot be known.",
             .fix = "Make the LV2 preset from the configuration list itself, with --sample-rate, "
                    "--input-channels and --output-channels choosing its entry, or from one of "
                    "its filters."});
    if (!filter)
        return;
    const auto& c = *filter;
    const auto low = static_cast<std::size_t>(identity::min_channels);
    const auto high = static_cast<std::size_t>(identity::max_channels);
    if (c.input_channels < low || c.input_channels > high || c.output_channels < low ||
        c.output_channels > high)
        throw ChannelLimit("Convolver presets support " + std::to_string(low) + " to " +
                           std::to_string(high) + " input and output channels; this filter has " +
                           channels_text(c.input_channels, c.output_channels));
    // The tool adds the fix to ChannelLimit (preset_main.cpp).
    if (format == Format::lv2 && !lv2_layout(c.input_channels, c.output_channels))
        throw detail::AdvisedError<std::invalid_argument>(
            {.problem = "no LV2 plug-in takes this filter's " +
                        channels_text(c.input_channels, c.output_channels),
             .cause = "The LV2 plug-in comes in fixed channel layouts (inputs->outputs: " +
                      lv2_layout_list() + ").",
             .fix = "Use the VST3 or AU plug-in for this filter, or ask for the layout to be added "
                    "(docs/develop/plugin-identities.md)."});
}
} // namespace

void check_writable(Format format, const HostState& state, std::string_view name) {
    check_listed_name(format, name);
    if (state.failed)
        throw detail::AdvisedError<std::invalid_argument>(
            {.problem = "this preset holds no filter to convert",
             .cause = "It was saved after a filter failed to load, so a plug-in loading it plays "
                      "silence.",
             .fix = "Make the preset from the IR, .cfg or configuration list instead."});
    // PLUG-12: the plug-ins refuse what they could not save, so no preset holds it.
    if (auto why = host_state_size_error(state); !why.empty())
        throw detail::AdvisedError<std::invalid_argument>(why);
    const auto playing = held(state);
    const bool any_bank_filter =
        state.bank && std::ranges::any_of(state.bank->slots,
                                          [](const HostSlot& s) { return s.filter || s.list; });
    if (!playing.filter && !playing.list && !any_bank_filter) {
        if (format == Format::lv2)
            throw detail::AdvisedError<std::invalid_argument>(
                {.problem = "this preset holds no filter, so it cannot become an LV2 preset",
                 .cause =
                     "Each LV2 preset belongs to the LV2 plug-in for its channel counts, and an "
                     "empty plug-in has none.",
                 .fix = "Make the LV2 preset from the IR, .cfg or configuration list instead."});
        return;
    }
    if (!state.bank) {
        check_filter(format, playing.filter, playing.list);
        return;
    }
    for (const auto& s : state.bank->slots)
        check_filter(format, s.filter.get(), s.list.get());
    if (format == Format::lv2 && !lv2_filter(state))
        throw detail::AdvisedError<std::invalid_argument>(
            {.problem = "the filters to compare are not for the same sample rate and channels, so "
                        "they cannot become one LV2 preset",
             .cause = "Each LV2 preset belongs to the LV2 plug-in for its channel counts, which "
                      "never change.",
             .fix = "Choose filters for the same rate and channels."});
}

PresetData::PresetData(const HostState& state, std::span<const Format> formats,
                       std::string_view name)
    : name_(name) {
    for (const auto format : formats)
        if (std::ranges::find(formats_, format) == formats_.end()) {
            check_writable(format, state, name);
            formats_.push_back(format);
            if (format == Format::lv2) {
                const auto& c = *lv2_filter(state);
                lv2_layout_ = presets::lv2_layout(c.input_channels, c.output_channels);
            } else if (format == Format::vst3) {
                filter_identity_ = filter_identity(state);
            }
        }
    encoded_ = encode_host_state(state);
}

void PresetData::write(Format format, const std::filesystem::path& path,
                       std::string_view filter_file_name) const {
    if (std::ranges::find(formats_, format) == formats_.end())
        throw std::logic_error("a preset written in a format its data was not checked for");
    auto bytes = [](std::string_view text) {
        return std::as_bytes(std::span(text.data(), text.size()));
    };
    switch (format) {
    case Format::vst3: {
        const auto data = vst3_file(encoded_, filter_name(filter_identity_, filter_file_name));
        detail::write_new_file(path, data);
        return;
    }
    case Format::au: {
        const auto text = au_text(encoded_, name_, filter_file_name);
        detail::write_new_file(path, bytes(text));
        return;
    }
    case Format::lv2: {
        const auto preset = lv2_text(*lv2_layout_, encoded_, name_);
        std::error_code error;
        detail::create_new_folder(path);
        try {
            detail::write_new_file(path / "manifest.ttl", bytes(preset.manifest));
            detail::write_new_file(path / "preset.ttl", bytes(preset.preset));
        } catch (const std::exception& e) {
            // Only what this call created: the folder was new and empty.
            std::filesystem::remove(path / "manifest.ttl", error);
            std::filesystem::remove(path / "preset.ttl", error);
            std::filesystem::remove(path, error);
            // IO-15: name a folder that stayed, so a retry is not refused
            // without a word.
            if (std::filesystem::symlink_status(path, error).type() !=
                std::filesystem::file_type::not_found)
                throw std::runtime_error(std::string(e.what()) + "; remove the incomplete folder " +
                                         detail::utf8_string(path) + " before retrying");
            throw;
        }
        return;
    }
    }
}
} // namespace convolver::presets
