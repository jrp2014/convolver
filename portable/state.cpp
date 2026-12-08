// SPDX-License-Identifier: GPL-2.0-or-later
#include "advice.hpp"
#include "bytes.hpp"
#include "convolver/host.hpp"
#include "true_stereo.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>

namespace convolver {
namespace {
// Version 2 adds flag 4, a failed initial load (owner's decision, 22 October
// 2026). Version 3 (VST3-4; owner's decision, 25 October 2026) is a superset
// of version 2 that also holds the settings, in five words after the flags:
// the gain in decibels and the mix as 64-bit doubles (low word first), then
// the latency in frames. Encoders write the lowest version that holds the
// state: 3 whenever it records settings, defaults included (PLUG-35; jrp,
// 12 November 2026: a preset a host saves at the defaults then resets them
// when chosen in the window), 2 for a failed load without them, 1 otherwise,
// so builds that read only version 1 keep reading every state without
// settings (presets from convolver-preset and the other formats' states).
// Version 4 (PLUG-10; jrp, 12 November 2026) is version 3 with one more word
// after the latency, the gain mode (GainMode's number), written only when the
// mode is not Set.
// Version 5 (PLUG-53; jrp, 26 November 2026: one preset name shared by every
// format) is written only for a state with a preset name. After the flags
// come the name's length in bytes and its bytes, padded with zeros to whole
// words; then, when flag 8 is set, the settings as in version 4, with any
// gain mode (Set too); then the filter as before.
// Version 6 (EDGE-1; jrp, 7 December 2026) is written only for a list kept
// whole (HostState::list). It is version 5 with flag 16 (a list follows) in
// place of flag 1, a name length that may be 0, and after the settings the
// entry count (2 to max_list_entries), then for each entry its position,
// its kind (bit 0 a sound file used directly, bit 1 B-format), its label's
// length (1 to max_list_label_bytes) and bytes, padded with zeros to whole
// words, and its filter as versions 1 to 5 store one
// (docs/develop/plugin-state-format.md).
constexpr std::uint32_t magic = 0x53564e43, version = 6;
constexpr std::size_t settings_words = 5;
// DIAG-29: what a reader says, after "the saved project or preset could not
// be read: " (state_read_message()), in the user's words.
constexpr auto damaged_settings = "its Gain, Mix, Latency or Gain mode setting is damaged";
constexpr auto more_than_needed = "it holds more data than its filter takes";
std::string too_large() {
    return "it is larger than Convolver's limit of " +
           std::to_string(max_host_state_bytes / (1024 * 1024)) + " MiB";
}
constexpr std::uint32_t settings_flag = 8; // Version 5: the settings follow.
constexpr std::uint32_t list_flag = 16;    // Version 6: a list follows.
constexpr auto damaged_list = "its list of filters is damaged";
// The words the settings take in this version (none before version 3).
constexpr std::size_t settings_words_in(std::uint32_t format) noexcept {
    return format >= 4 ? settings_words + 1 : format == 3 ? settings_words : 0;
}
// The words a preset name takes: its length, then its bytes in whole words.
constexpr std::size_t name_words(std::size_t bytes) noexcept {
    return bytes ? 1 + (bytes + 3) / 4 : 0;
}
// A preset name and the settings fit in the room kept for them, so naming a
// filter never makes it too large to save.
static_assert((name_words(max_preset_name_bytes) + settings_words + 1) * 4 <=
              host_settings_room_bytes);
// PLUG-58: everything before the filter fits in host_state_header_bytes.
static_assert((3 + name_words(max_preset_name_bytes) + settings_words + 1) * 4 <=
              host_state_header_bytes);
// The version encode_host_state() writes for this state.
std::uint32_t state_version(const HostStateView& state) noexcept {
    if (state.list)
        return 6;
    if (!state.preset_name.empty())
        return 5;
    if (state.settings && state.settings->gain_mode != GainMode::set)
        return 4;
    if (state.settings)
        return 3;
    return state.failed ? 2 : 1;
}
// PERF-53: writes the state through `write` in pieces: words gathered in a
// small buffer, and an impulse's samples on a little-endian system straight
// from the filter, so the encoder holds no copy of the filter itself.
struct Writer {
    const HostStateWrite& write;
    std::array<std::byte, 4096> buffer{};
    std::size_t buffered = 0;
    std::size_t written = 0; // Including what is buffered.
    void reserve(std::size_t bytes) {
        if (bytes > max_host_state_bytes || written > max_host_state_bytes - bytes)
            throw std::length_error("host state exceeds limit");
        written += bytes;
    }
    void flush() {
        if (buffered)
            write(std::span<const std::byte>(buffer).first(buffered));
        buffered = 0;
    }
    void word(std::size_t n) {
        if (n > std::numeric_limits<std::uint32_t>::max())
            throw std::length_error("host state exceeds limit");
        reserve(4);
        if (buffered + 4 > buffer.size())
            flush();
        detail::write_le32(std::span(buffer).subspan(buffered), static_cast<std::uint32_t>(n));
        buffered += 4;
    }
    void sample(float v) {
        word(std::bit_cast<std::uint32_t>(v));
    }
    // PERF-25 (jrp's review of 7bd024f): an impulse's samples in one piece.
    // The state is little-endian, so on a little-endian system each float's
    // bytes are already the bytes sample() writes and are written as they
    // lie; other systems write them a word at a time. Same bytes, same limit.
    void samples(std::span<const float> values) {
        if constexpr (std::endian::native == std::endian::little) {
            const auto raw = std::as_bytes(values);
            reserve(raw.size());
            flush();
            if (!raw.empty())
                write(raw);
        } else {
            for (auto v : values)
                sample(v);
        }
    }
    void number(double v) {
        const auto bits = std::bit_cast<std::uint64_t>(v);
        word(static_cast<std::uint32_t>(bits));
        word(static_cast<std::uint32_t>(bits >> 32));
    }
    // A length in bytes, then the bytes, zero-padded to whole words.
    void text(std::string_view t) {
        word(t.size());
        for (std::size_t i = 0; i < t.size(); i += 4) {
            std::uint32_t packed = 0;
            for (std::size_t j = 0; j < 4 && i + j < t.size(); ++j)
                packed |= std::uint32_t{static_cast<unsigned char>(t[i + j])} << (8 * j);
            word(packed);
        }
    }
    // One filter record, as every version stores it.
    void filter(const Configuration& c) {
        word(c.sample_rate);
        word(c.input_channels);
        word(c.output_channels);
        word(c.channel_mask);
        for (const auto* delays : {&c.input_delays, &c.output_delays}) {
            word(delays->size());
            for (auto d : *delays)
                word(d);
        }
        word(c.paths.size());
        for (const auto& p : c.paths) {
            word(p.impulse.size());
            samples(p.impulse);
            for (const auto* routes : {&p.inputs, &p.outputs}) {
                word(routes->size());
                for (const auto& r : *routes) {
                    word(r.channel);
                    sample(r.gain);
                }
            }
        }
    }
};
// EDGE-1: what a list must be to be saved, or decoded: `with_other` when the
// state also holds a filter or a failed load.
void check_host_list(const HostList& list, bool with_other) {
    if (with_other || list.size() < 2 || list.size() > max_list_entries)
        throw std::invalid_argument(damaged_list);
    std::uint32_t last = 0;
    for (const auto& e : list) {
        if (e.position <= last || !e.filter || (e.ambisonic && !e.sound_file) || e.label.empty() ||
            e.label.size() > max_list_label_bytes || !detail::valid_utf8(e.label))
            throw std::invalid_argument(damaged_list);
        last = e.position;
        validate_configuration(*e.filter);
        // An IR file is kept as read; its default routings come from that.
        if (e.sound_file && !detail::read_as_is(*e.filter))
            throw std::invalid_argument(damaged_list);
    }
}
// Reads a state from bytes in memory (`data`) or, PERF-53, through `read`
// (`left` bytes), so a stream is decoded in place, a word or an impulse at
// a time, without first holding all of it.
struct Reader {
    std::span<const std::byte> data;
    const HostStateRead* read = nullptr;
    std::size_t left = data.size();
    void take(std::span<std::byte> into) {
        if (left < into.size())
            throw detail::AdvisedError<std::invalid_argument>(detail::state_cut_short());
        if (read) {
            if (!into.empty())
                (*read)(into);
        } else {
            if (!into.empty())
                std::memcpy(into.data(), data.data(), into.size());
            data = data.subspan(into.size());
        }
        left -= into.size();
    }
    std::uint32_t word() {
        std::array<std::byte, 4> bytes{};
        take(bytes);
        return detail::read_le32(bytes);
    }
    std::uint32_t count(std::size_t limit, std::size_t bytes_per_item = 4) {
        auto n = word();
        if (n > limit)
            throw std::invalid_argument("it records a size larger than Convolver allows");
        // More items than the bytes left can hold: the data stops short.
        if (n > left / bytes_per_item)
            throw detail::AdvisedError<std::invalid_argument>(detail::state_cut_short());
        return n;
    }
    float sample() {
        return std::bit_cast<float>(word());
    }
    // PERF-30: an impulse's samples in one copy, the reverse of
    // Writer::samples(). On a little-endian system each word's bytes are
    // already the float's bytes; other systems read them a word at a time.
    // n comes from count(), which has checked that the bytes are there.
    void samples(std::vector<float>& out, std::size_t n) {
        if constexpr (std::endian::native == std::endian::little) {
            out.resize(n);
            take(std::as_writable_bytes(std::span(out)));
        } else {
            out.reserve(n);
            while (n--)
                out.push_back(sample());
        }
    }
    double number() {
        const std::uint64_t low = word();
        return std::bit_cast<double>(low | (std::uint64_t{word()} << 32));
    }
    // Writer::text()'s bytes, at most `limit` of them; `damaged` when the
    // padding is not zeros.
    std::string text(std::size_t limit, const char* damaged) {
        const auto size = count(limit, 1);
        std::string t(size, '\0');
        for (std::size_t i = 0; i < size; i += 4) {
            const auto packed = word();
            for (std::size_t j = 0; j < 4; ++j) {
                const auto byte = static_cast<char>((packed >> (8 * j)) & 0xff);
                if (i + j < size)
                    t[i + j] = byte;
                else if (byte != 0)
                    throw std::invalid_argument(damaged);
            }
        }
        return t;
    }
};
std::size_t add(std::size_t a, std::size_t b) noexcept {
    return b > std::numeric_limits<std::size_t>::max() - a ? std::numeric_limits<std::size_t>::max()
                                                           : a + b;
}
// The words of one filter record, saturating.
std::size_t filter_words(const Configuration& c) noexcept {
    // Rate, channels, mask; the delay counts and delays; the path count.
    std::size_t words = 4 + 1 + 1 + 1;
    words = add(add(words, c.input_delays.size()), c.output_delays.size());
    for (const auto& p : c.paths) {
        // The impulse's length and samples; each route list's count, and a
        // channel and a gain per route.
        words = add(words, 3);
        words = add(words, p.impulse.size());
        words = add(add(words, p.inputs.size()), p.inputs.size());
        words = add(add(words, p.outputs.size()), p.outputs.size());
    }
    return words;
}
// The words of a list entry's position, kind and label (EDGE-1).
std::size_t entry_words(const HostListEntry& e) noexcept {
    return 2 + 1 + (e.label.size() + 3) / 4;
}
// The words before the filter or list: the name and the settings.
std::size_t header_words(const HostStateView& state, std::uint32_t format) noexcept {
    if (format >= 6) // The name's length is there even for no name.
        return 1 + (state.preset_name.size() + 3) / 4 + (state.settings ? settings_words + 1 : 0);
    if (format >= 5)
        return name_words(state.preset_name.size()) + (state.settings ? settings_words + 1 : 0);
    return settings_words_in(format);
}
// The words encode_host_state() writes, saturating.
std::size_t encoded_words(const HostStateView& state) noexcept {
    // Magic, version, flags.
    auto words = add(3, header_words(state, state_version(state)));
    if (state.list) {
        words = add(words, 1); // The entry count.
        for (const auto& e : *state.list)
            words = add(add(words, entry_words(e)), e.filter ? filter_words(*e.filter) : 0);
        return words;
    }
    return state.configuration ? add(words, filter_words(*state.configuration)) : words;
}
std::size_t samples(const Configuration& c) noexcept {
    std::size_t n = 0;
    for (const auto& p : c.paths)
        n = add(n, p.impulse.size());
    return n;
}
std::size_t samples(const HostStateView& state) noexcept {
    std::size_t n = 0;
    if (state.list)
        for (const auto& e : *state.list)
            n = add(n, e.filter ? samples(*e.filter) : 0);
    else if (state.configuration)
        n = samples(*state.configuration);
    return n;
}
// Four bytes a word, saturating.
std::size_t word_bytes(std::size_t words) noexcept {
    return words > std::numeric_limits<std::size_t>::max() / 4
               ? std::numeric_limits<std::size_t>::max()
               : words * 4;
}
} // namespace
std::size_t encoded_host_state_size(const HostStateView& state) noexcept {
    return word_bytes(encoded_words(state));
}
HostStateView view_of(const HostState& state) noexcept {
    return {state.configuration ? &*state.configuration : nullptr,
            state.bypass,
            state.failed,
            state.settings,
            state.preset_name,
            state.list.get()};
}
std::size_t encoded_host_state_size(const HostState& state) noexcept {
    return encoded_host_state_size(view_of(state));
}
std::vector<std::byte> encode_host_state(const HostState& state) {
    return encode_host_state(view_of(state));
}
bool storable_host_list(const HostList& list) {
    try {
        check_host_list(list, false);
        return true;
    } catch (const std::logic_error&) { // Also the engine's limits (std::length_error).
        return false;
    }
}
Advice host_state_size_error(const HostState& whole) {
    const auto state = view_of(whole);
    // PLUG-13: a fixed room for the settings is kept whether or not the
    // state holds them yet, so a filter accepted at default settings still
    // saves once a VST3 setting changes (jrp's review of 276c7dc), now and
    // after later settings are added.
    static_assert(settings_words_in(version) * 4 <= host_settings_room_bytes);
    // PLUG-53: the preset name's words come out of the same room. EDGE-1:
    // a list keeps the room once, not for each entry; its entries' positions,
    // kinds and labels count as samples do.
    auto words = encoded_words(state);
    words -= header_words(state, state_version(state));
    if (state.configuration || state.list)
        words = add(words, host_settings_room_bytes / 4);
    const auto size = word_bytes(words);
    if (size <= max_host_state_bytes)
        return {};
    // Each sample takes 4 bytes, less the room kept; the rest (rates,
    // counts, routes) is small.
    constexpr auto limit_samples = (max_host_state_bytes - host_settings_room_bytes) / 4;
    const auto n = samples(state);
    // PLUG-70: versions before it kept 256 bytes, so a state within the
    // difference may have been saved by one of them; say so only then.
    constexpr std::size_t earlier_room_bytes = 256;
    const bool earlier_could_save =
        size <= max_host_state_bytes + host_settings_room_bytes - earlier_room_bytes;
    return {std::string(state.list ? "the list is too large to save: the samples of the entries "
                                     "it keeps, "
                                   : "the filter is too large to save: its ") +
                std::to_string(n) + " samples" + (state.list ? "," : "") + " would take " +
                std::to_string(size) + " bytes",
            "Projects and presets hold at most " + std::to_string(max_host_state_bytes) +
                " bytes (64 MiB) of Convolver's data, with " +
                std::to_string(host_settings_room_bytes) +
                " bytes kept for the plug-in's settings and a preset name: just under " +
                std::to_string(limit_samples) + " samples of all the impulse responses together." +
                (earlier_could_save
                     ? " Earlier versions kept less room, so a project or preset they saved within "
                       "960 samples of their own limit no longer opens."
                     : ""),
            state.list
                ? "Choose a smaller list, or one of its filters on its own: a list keeps every "
                  "entry that suits some sample rate it names and 1 to 8 inputs and outputs, "
                  "and saves them all with the project."
                : "Shorten the impulse responses (most of a long one's end is usually "
                  "silence) or use fewer of them.",
            "Plug-ins refuse it so that a project never holds a filter it cannot save; the "
            "convolver command-line tool can still render with it."};
}
void encode_host_state(const HostStateView& state, const HostStateWrite& write) {
    if (state.configuration)
        validate_configuration(*state.configuration);
    if (state.failed && state.configuration)
        throw std::invalid_argument("a failed load holds no filter");
    if (state.list)
        check_host_list(*state.list, state.configuration != nullptr || state.failed);
    if (!state.preset_name.empty() && !storable_preset_name(state.preset_name))
        throw std::invalid_argument("the preset name cannot be saved");
    // Refused before anything is written.
    const auto size = encoded_host_state_size(state);
    if (size > max_host_state_bytes)
        throw std::length_error("host state exceeds limit");
    Writer w{write};
    const auto format = state_version(state);
    w.word(magic);
    w.word(format);
    w.word((state.configuration ? 1 : 0) | (state.bypass ? 2 : 0) | (state.failed ? 4 : 0) |
           (format >= 5 && state.settings ? settings_flag : 0) | (state.list ? list_flag : 0));
    if (format >= 5)
        w.text(state.preset_name);
    if (format >= 3 && (format < 5 || state.settings)) {
        w.number(state.settings->gain_db);
        w.number(state.settings->mix);
        w.word(state.settings->latency);
        if (format >= 4)
            w.word(static_cast<std::size_t>(state.settings->gain_mode));
    }
    if (state.list) {
        w.word(state.list->size());
        for (const auto& e : *state.list) {
            w.word(e.position);
            w.word((e.sound_file ? 1U : 0U) | (e.ambisonic ? 2U : 0U));
            w.text(e.label);
            w.filter(*e.filter);
        }
    }
    if (state.configuration)
        w.filter(*state.configuration);
    w.flush();
    if (w.written != size)
        throw std::logic_error("host state size miscounted");
}
std::vector<std::byte> encode_host_state(const HostStateView& state) {
    // Reserved exactly, so a large state is never copied while it grows; the
    // size is checked first, so nothing is allocated for one too large.
    std::vector<std::byte> data;
    if (const auto size = encoded_host_state_size(state); size <= max_host_state_bytes)
        data.reserve(size);
    encode_host_state(state, [&](std::span<const std::byte> part) {
        data.insert(data.end(), part.begin(), part.end());
    });
    return data;
}
void encode_host_state(const HostStateView& state, std::span<std::byte> into) {
    std::size_t at = 0;
    if (into.size() != encoded_host_state_size(state))
        throw std::invalid_argument("host state storage is not the state's size");
    encode_host_state(state, [&](std::span<const std::byte> part) {
        if (part.size() > into.size() - at)
            throw std::logic_error("host state size miscounted");
        std::memcpy(into.data() + at, part.data(), part.size());
        at += part.size();
    });
}
namespace {
// Everything before the filter, for both decoders.
HostStateHeader read_header(Reader& r) {
    if (r.word() != magic)
        throw std::invalid_argument("it was not saved by Convolver");
    const auto format = r.word();
    if (format > version)
        throw detail::AdvisedError<NewerHostState>(
            {"it was saved by a newer version of Convolver (state version " +
                 std::to_string(format) + "; this version reads versions 1 to " +
                 std::to_string(version) + ")",
             {},
             "Update Convolver to load it, or make the preset again from its .cfg with this "
             "version's convolver-preset.",
             {}});
    if (format < 1)
        throw std::invalid_argument("its version number, " + std::to_string(format) +
                                    ", is not one Convolver writes");
    auto flags = r.word();
    // Version 2 only ever marks a failed load (flag 4); a failed load never
    // holds a filter. Versions 3 to 5 may mark one or not; only versions 5
    // and 6 have flag 8 (the settings follow). Version 6 always has flag 16
    // (a list follows), never with a filter or a failed load.
    if (flags > (format == 1  ? 3U
                 : format < 5 ? 7U
                 : format < 6 ? 15U
                              : 31U) ||
        (flags & 5) == 5 || (format == 2 && !(flags & 4)) ||
        (format == 6 && ((flags & list_flag) == 0 || (flags & 5) != 0)))
        throw std::invalid_argument("its record of what it holds is damaged");
    HostStateHeader header;
    header.filter = (flags & 1) != 0;
    header.bypass = (flags & 2) != 0;
    header.failed = (flags & 4) != 0;
    header.list = (flags & list_flag) != 0;
    if (format >= 5) {
        auto name = r.text(max_preset_name_bytes, "its preset name is damaged");
        // Version 5 is written only for a name, and only a storable one;
        // version 6 for a list, named or not.
        if ((format == 5 || !name.empty()) && !storable_preset_name(name))
            throw std::invalid_argument("its preset name is damaged");
        header.preset_name = std::move(name);
    }
    if (format >= 3 && (format < 5 || (flags & settings_flag))) {
        HostSettings settings;
        settings.gain_db = r.number();
        settings.mix = r.number();
        settings.latency = r.word();
        if (format >= 4) {
            const auto mode = r.word();
            // Version 4 is written only for a mode other than Set; version 5
            // for any.
            if ((format == 4 && mode == 0) || mode >= gain_mode_count)
                throw std::invalid_argument(damaged_settings);
            settings.gain_mode = static_cast<GainMode>(mode);
        }
        if (!std::isfinite(settings.gain_db) || settings.gain_db < min_gain_db ||
            settings.gain_db > max_gain_db || !std::isfinite(settings.mix) || settings.mix < 0 ||
            settings.mix > 1 ||
            std::find(host_latencies.begin(), host_latencies.end(), settings.latency) ==
                host_latencies.end())
            throw std::invalid_argument(damaged_settings);
        header.settings = settings;
    }
    return header;
}
} // namespace
HostStateHeader decode_host_state_header(std::span<const std::byte> start, std::size_t size) {
    if (size > max_host_state_bytes)
        throw std::length_error(too_large());
    if (start.size() > size)
        throw std::invalid_argument("host state header beyond the state");
    Reader r{start.first(std::min(start.size(), host_state_header_bytes))};
    auto header = read_header(r);
    // With no filter the state ends with its header, as decode_host_state()
    // requires.
    const auto read = std::min(start.size(), host_state_header_bytes) - r.left;
    if (!header.filter && !header.list && read != size)
        throw std::invalid_argument(more_than_needed);
    return header;
}
namespace {
Configuration read_filter(Reader& r);
HostState decode(Reader& r) {
    auto header = read_header(r);
    HostState state;
    state.bypass = header.bypass;
    state.failed = header.failed;
    state.settings = header.settings;
    state.preset_name = std::move(header.preset_name);
    if (header.list) {
        // Each entry takes at least 11 words: its position, kind, label's
        // length and one word of it, and a filter's seven.
        auto n = r.count(max_list_entries, 44);
        if (n < 2)
            throw std::invalid_argument(damaged_list);
        HostList list;
        list.reserve(n);
        while (n--) {
            HostListEntry e;
            e.position = r.word();
            const auto kind = r.word();
            if (kind > 3)
                throw std::invalid_argument(damaged_list);
            e.sound_file = (kind & 1) != 0;
            e.ambisonic = (kind & 2) != 0;
            e.label = r.text(max_list_label_bytes, damaged_list);
            e.filter = std::make_shared<const Configuration>(read_filter(r));
            list.push_back(std::move(e));
        }
        check_host_list(list, false);
        state.list = std::make_shared<const HostList>(std::move(list));
    }
    if (header.filter)
        state.configuration = read_filter(r);
    if (r.left)
        throw std::invalid_argument(more_than_needed);
    return state;
}
Configuration read_filter(Reader& r) {
    {
        Configuration c;
        auto rate = r.word();
        if (rate > static_cast<std::uint32_t>(max_sample_rate))
            throw std::invalid_argument("its filter's sample rate, " + std::to_string(rate) +
                                        " Hz, is above Convolver's limit of " +
                                        std::to_string(max_sample_rate) + " Hz");
        c.sample_rate = static_cast<int>(rate);
        c.input_channels = r.word();
        c.output_channels = r.word();
        c.channel_mask = r.word();
        for (auto* delays : {&c.input_delays, &c.output_delays}) {
            auto n = r.count(max_channel_count);
            delays->reserve(n);
            while (n--)
                delays->push_back(r.word());
        }
        auto paths = r.count(4096, 12);
        c.paths.reserve(paths);
        while (paths--) {
            FilterPath p;
            r.samples(p.impulse, r.count(max_host_state_bytes / 4));
            for (auto* routes : {&p.inputs, &p.outputs}) {
                auto count = r.count(4096, 8);
                routes->reserve(count);
                while (count--) {
                    auto channel = r.word();
                    auto gain = r.sample();
                    routes->push_back({channel, gain});
                }
            }
            c.paths.push_back(std::move(p));
        }
        validate_configuration(c);
        return c;
    }
}
} // namespace
HostState decode_host_state(std::span<const std::byte> bytes) {
    if (bytes.size() > max_host_state_bytes)
        throw std::length_error(too_large());
    Reader r{bytes};
    return decode(r);
}
HostState decode_host_state(std::size_t size, const HostStateRead& read) {
    if (size > max_host_state_bytes)
        throw std::length_error(too_large());
    Reader r{{}, &read, size};
    return decode(r);
}
// In state.cpp, beside the codec it matches, so the state's fuzz target
// needs nothing of HostFilter (CI-34).
bool same_configuration(const Configuration& a, const Configuration& b) noexcept {
    const auto same_floats = [](float x, float y) {
        return std::bit_cast<std::uint32_t>(x) == std::bit_cast<std::uint32_t>(y);
    };
    // PERF-30: an impulse's samples compared in one pass, by their bytes, so
    // that -0 differs from +0 and a NaN equals itself, as same_floats does.
    const auto same_samples = [](const std::vector<float>& x, const std::vector<float>& y) {
        return x.size() == y.size() &&
               (x.empty() || std::memcmp(x.data(), y.data(), x.size() * sizeof(float)) == 0);
    };
    const auto same_routes = [&](const std::vector<Route>& x, const std::vector<Route>& y) {
        return std::equal(x.begin(), x.end(), y.begin(), y.end(),
                          [&](const Route& r, const Route& t) {
                              return r.channel == t.channel && same_floats(r.gain, t.gain);
                          });
    };
    return a.sample_rate == b.sample_rate && a.input_channels == b.input_channels &&
           a.output_channels == b.output_channels && a.channel_mask == b.channel_mask &&
           a.input_delays == b.input_delays && a.output_delays == b.output_delays &&
           std::equal(a.paths.begin(), a.paths.end(), b.paths.begin(), b.paths.end(),
                      [&](const FilterPath& x, const FilterPath& y) {
                          return same_samples(x.impulse, y.impulse) &&
                                 same_routes(x.inputs, y.inputs) &&
                                 same_routes(x.outputs, y.outputs);
                      });
}

bool same_host_state(const HostStateView& a, const HostStateView& b) noexcept {
    // What encode_host_state() writes: the version (from the name and the
    // settings), the flags, the name, the settings it keeps (doubles by
    // their bits, as it stores them) and the filter.
    const auto bits = [](double v) { return std::bit_cast<std::uint64_t>(v); };
    const auto format = state_version(a);
    if (format != state_version(b) || a.bypass != b.bypass || a.failed != b.failed ||
        a.preset_name != b.preset_name || a.settings.has_value() != b.settings.has_value() ||
        (a.configuration != nullptr) != (b.configuration != nullptr) ||
        (a.list != nullptr) != (b.list != nullptr))
        return false;
    if (format >= 3 && a.settings) {
        const auto &x = *a.settings, &y = *b.settings;
        if (bits(x.gain_db) != bits(y.gain_db) || bits(x.mix) != bits(y.mix) ||
            x.latency != y.latency || (format >= 4 && x.gain_mode != y.gain_mode))
            return false;
    }
    if (a.list && a.list != b.list &&
        !std::equal(a.list->begin(), a.list->end(), b.list->begin(), b.list->end(),
                    [](const HostListEntry& x, const HostListEntry& y) {
                        return x.position == y.position && x.sound_file == y.sound_file &&
                               x.ambisonic == y.ambisonic && x.label == y.label &&
                               (x.filter == y.filter || same_configuration(*x.filter, *y.filter));
                    }))
        return false;
    return !a.configuration || a.configuration == b.configuration ||
           same_configuration(*a.configuration, *b.configuration);
}

std::string list_label(std::string_view name) {
    auto size = std::min(name.size(), max_list_label_bytes);
    // Back to the start of a character: a continuation byte is 10xxxxxx.
    while (size > 0 && size < name.size() &&
           (static_cast<unsigned char>(name[size]) & 0xc0) == 0x80)
        --size;
    std::string label(name.substr(0, size));
    if (label.empty() || !detail::valid_utf8(label))
        return "entry";
    return label;
}

bool storable_preset_name(std::string_view name) noexcept {
    return !name.empty() && name.size() <= max_preset_name_bytes && detail::valid_utf8(name) &&
           std::none_of(name.begin(), name.end(), [](char c) {
               const auto byte = static_cast<unsigned char>(c);
               return byte < 0x20 || byte == 0x7f;
           });
}
} // namespace convolver
