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
#include <utility>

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
// Version 7 (EDGE-4, EDGE-20, EDGE-12; jrp, 26 December 2026) is written only
// for a bank of filters, output settings or "Never play unfiltered sound", or
// for a filter or list that fits only with its samples packed.
// Its preset name and settings are version 6's; then come the slots with
// their names, the output settings, and last the filters, so a reader of the
// names never reads samples. A filter record gains its loudness and, for each
// impulse, how its samples are packed.
// Version 8 (EDGE-14, EDGE-26, EDGE-13; jrp, 28 December 2026) is written only
// when Match loudness, Width or Report filter delay is not at its default. It
// is what version 5, 6 or 7 would be for the state, always with a name length
// and settings, with flag 512: after the Gain mode come a word (bit 0 Match
// loudness, bit 1 Report filter delay) and the width as a double. The filter
// is stored as before, so a change of these settings never makes a state that
// could be saved too large.
constexpr std::uint32_t magic = 0x53564e43;
constexpr std::size_t settings_words = 5, wet_words = 3; // wet_words: version 8's.
// DIAG-29: what a reader says, after "the saved project or preset could not
// be read: " (state_read_message()), in the user's words.
constexpr auto damaged_settings = "one of its settings, such as Gain, Mix or Latency, is damaged";
constexpr auto more_than_needed = "it holds more data than its filter takes";
std::string too_large() {
    return "it is larger than Convolver's limit of " +
           std::to_string(max_host_state_bytes / (1024 * 1024)) + " MiB";
}
constexpr std::uint32_t settings_flag = 8; // Version 5: the settings follow.
constexpr std::uint32_t list_flag = 16;    // Version 6: a list follows.
constexpr auto damaged_list = "its list of filters is damaged";
constexpr std::uint32_t slots_flag = 32; // Version 7: the slots follow.
constexpr std::uint32_t outputs_flag = 64;
constexpr std::uint32_t never_unfiltered_recorded = 128, never_unfiltered_ticked = 256;
constexpr std::uint32_t version_7_flags = 2 | 4 | settings_flag | slots_flag | outputs_flag |
                                          never_unfiltered_recorded | never_unfiltered_ticked;
constexpr std::uint32_t wet_flag = 512; // Version 8.
constexpr std::uint32_t no_partner = max_bank_slots;
constexpr auto damaged_bank = "its record of its filters' names and matching is damaged";
constexpr auto damaged_outputs = "its output settings are damaged";
constexpr auto damaged_filter = "its filter's samples are damaged";
// Reject settings the host would be unable to restore, before writing
// anything. A mode read from the wire is range-checked before narrowing.
void check_settings(const HostSettings& settings) {
    if (!std::isfinite(settings.gain_db) || settings.gain_db < min_gain_db ||
        settings.gain_db > max_gain_db || !std::isfinite(settings.mix) || settings.mix < 0 ||
        settings.mix > 1 || !std::isfinite(settings.width) || settings.width < 0 ||
        settings.width > max_width ||
        static_cast<std::size_t>(settings.gain_mode) >= gain_mode_count ||
        std::ranges::find(host_latencies, settings.latency) == host_latencies.end())
        throw std::invalid_argument(damaged_settings);
}
// A length word even for an unnamed list, then the bytes in whole words.
constexpr std::size_t name_words(std::size_t bytes) noexcept {
    return 1 + (bytes + 3) / 4;
}
// A preset name and the settings fit in the room kept for them, so naming a
// filter never makes it too large to save.
static_assert((name_words(max_preset_name_bytes) + settings_words + 1 + wet_words) * 4 <=
              host_settings_room_bytes);
// PLUG-58: everything before the filter fits in host_state_header_bytes.
static_assert((3 + name_words(max_preset_name_bytes) + settings_words + 1 + wet_words) * 4 <=
              host_state_header_bytes);
// PLUG-58: so does everything before version 7's output settings: the bank's
// four words, and for each slot four words, two doubles and two names.
static_assert((3 + name_words(max_preset_name_bytes) + settings_words + 1 + wet_words + 4 +
               max_bank_slots * (4 + 4 + name_words(max_preset_name_bytes) +
                                 name_words(max_slot_source_bytes))) *
                  4 <=
              host_state_header_bytes);
constexpr bool control_character(char c) noexcept {
    const auto byte = static_cast<unsigned char>(c);
    return byte < 0x20 || byte == 0x7f;
}
// UTF-8 without control characters, of at most `limit` bytes; empty is fine.
bool storable_text(std::string_view text, std::size_t limit) noexcept {
    return text.size() <= limit && detail::valid_utf8(text) &&
           std::ranges::none_of(text, control_character);
}
// How version 7 stores an impulse's samples: as floats, or as the 16-bit or
// 24-bit integers they came from, with no gaps, when each float comes back
// bit for bit (EDGE-12). The number is the one stored.
enum class Packing : std::uint32_t { floats = 0, int16 = 1, int24 = 2 };
constexpr std::size_t packed_sample_bytes(Packing p) noexcept {
    return p == Packing::floats ? 4 : p == Packing::int16 ? 2 : 3;
}
// The words `n` samples take, the last one zero-padded, saturating.
std::size_t packed_words(std::size_t n, Packing p) noexcept {
    if (p == Packing::floats)
        return n;
    if (n > std::numeric_limits<std::size_t>::max() / 3 - 1)
        return std::numeric_limits<std::size_t>::max();
    return (n * packed_sample_bytes(p) + 3) / 4;
}
constexpr float packed_scale(Packing p) noexcept {
    return p == Packing::int16 ? 0x1p15F : 0x1p23F;
}
// Whether a sample is a whole number of steps in range. Negative zero, which
// an integer cannot hold, is not; nor is a value that is not finite. Zeros and
// subnormals are told by their bits, so the answer is the same on a thread
// that treats subnormals as zero.
bool packs(float v, float scale) noexcept {
    const auto bits = std::bit_cast<std::uint32_t>(v);
    if ((bits & 0x7f800000) == 0)
        return bits == 0;
    const auto scaled = v * scale; // Exact: a power of two, and no overflow in range.
    return scaled >= -scale && scaled < scale && scaled == std::trunc(scaled);
}
Packing packing_of(std::span<const float> samples) noexcept {
    auto packing = Packing::int16;
    for (const auto v : samples) {
        if (packing == Packing::int16 && !packs(v, packed_scale(Packing::int16)))
            packing = Packing::int24;
        if (packing == Packing::int24 && !packs(v, packed_scale(Packing::int24)))
            return Packing::floats;
    }
    return samples.empty() ? Packing::floats : packing;
}
// The figure as the state can hold it.
HostLoudness storable_loudness(const HostLoudness& l) noexcept {
    if (l.state != HostLoudness::State::measured)
        return {l.state, 0};
    if (l.db < min_loudness_db)
        return {HostLoudness::State::silent, 0};
    if (l.db <= max_loudness_db)
        return l;
    return {}; // Above the range, or not a number.
}
// What a state's one filter or list is as a version 7 slot.
const HostSlotHead& plain_slot(bool list) noexcept {
    static const HostSlotHead filter{}, whole{.kind = HostSlotHead::Kind::list};
    return list ? whole : filter;
}
// Whether the state holds what only version 7 can say.
bool says_version_7(const HostStateView& state) noexcept {
    return state.bank || state.outputs || state.never_unfiltered;
}
// Whether the state holds what only version 8 can say.
bool says_version_8(const HostStateView& state) noexcept {
    const auto& s = state.settings;
    return s && (s->match_loudness || s->width != 1 || s->report_filter_delay);
}
// The version whose layout this state takes, version 8's part and its size
// aside (state_layout()).
std::uint32_t version_for_contents(const HostStateView& state) noexcept {
    if (says_version_7(state))
        return 7;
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
        if (!std::in_range<std::uint32_t>(n))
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
    // Version 7: samples as integers, least significant byte first.
    void packed(std::span<const float> values, Packing packing) {
        const auto scale = packed_scale(packing);
        const auto width = packed_sample_bytes(packing);
        std::uint64_t pending = 0;
        std::size_t bytes = 0;
        for (const auto v : values) {
            const auto whole = static_cast<std::uint32_t>(static_cast<std::int32_t>(v * scale));
            const auto kept = whole & (packing == Packing::int16 ? 0xffffU : 0xffffffU);
            pending |= std::uint64_t{kept} << (8 * bytes);
            bytes += width;
            if (bytes >= 4) {
                word(static_cast<std::uint32_t>(pending));
                pending >>= 32;
                bytes -= 4;
            }
        }
        if (bytes)
            word(static_cast<std::uint32_t>(pending));
    }
    void loudness(const HostLoudness& given) {
        const auto l = storable_loudness(given);
        word(static_cast<std::size_t>(l.state));
        number(l.db);
    }
    void slot(const HostSlotHead& s, bool delays_known) {
        word(s.letter);
        word(static_cast<std::size_t>(s.kind));
        word((s.reference ? 1U : 0U) | (s.preset_name ? 2U : 0U));
        word(s.entry);
        number(std::max(s.offset_db, min_slot_offset_db));
        number(delays_known ? s.delay_ms : 0);
        text(s.name);
        text(s.source);
    }
    // One filter record, as versions 1 to 6 store it or, `packs`, version 7.
    void filter(const Configuration& c, bool packs = false) {
        word(static_cast<std::size_t>(c.sample_rate));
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
            const auto packing = packs ? packing_of(p.impulse) : Packing::floats;
            if (packs)
                word(static_cast<std::size_t>(packing));
            if (packing == Packing::floats)
                samples(p.impulse);
            else
                packed(p.impulse, packing);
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
// state also holds a filter or a failed load. PERF-84: `validated` when its
// filters were validated already, so each is validated once.
void check_host_list(const HostList& list, bool with_other, bool validated) {
    if (with_other || list.size() < 2 || list.size() > max_list_entries)
        throw std::invalid_argument(damaged_list);
    std::uint32_t last = 0;
    for (const auto& e : list) {
        if (e.position <= last || !e.filter || (e.ambisonic && !e.sound_file) || e.label.empty() ||
            e.label.size() > max_list_label_bytes || !detail::valid_utf8(e.label))
            throw std::invalid_argument(damaged_list);
        last = e.position;
        if (!validated)
            validate_configuration(*e.filter);
        // An IR file is kept as read; its default routings come from that.
        if (e.sound_file && !detail::read_as_is(*e.filter))
            throw std::invalid_argument(damaged_list);
    }
}
// Version 7: what the slots must be, whatever their filters hold. The writer
// raises an offset below the range to its end, so there `min_offset_db` is
// minus infinity.
template <class Slots>
void check_slots(const HostBankHead& bank, const Slots& slots, double min_offset_db) {
    const auto damaged = [](bool bad) {
        if (bad)
            throw std::invalid_argument(damaged_bank);
    };
    const auto within = [](double v, double low, double high) {
        return std::isfinite(v) && v >= low && v <= high;
    };
    const auto count = std::size(slots);
    damaged(count < 1 || count > max_bank_slots);
    bool plays = false, partner = false, reference = false, no_filter = false;
    std::optional<std::uint32_t> last;
    for (const HostSlotHead& s : slots) {
        const bool none = s.kind == HostSlotHead::Kind::no_filter;
        damaged(s.letter >= max_bank_slots || (last && s.letter <= *last));
        damaged(none && (no_filter || s.reference || !s.source.empty() || count == 1));
        damaged(s.reference && reference);
        damaged(s.preset_name && (s.name.empty() || count == 1));
        damaged(s.entry != 0 && (s.kind != HostSlotHead::Kind::list || !bank.delays_known));
        damaged(!(s.offset_db >= min_offset_db && s.offset_db <= 0));
        damaged(!within(s.delay_ms, 0, bank.delays_known ? max_slot_delay_ms : 0));
        damaged(!storable_text(s.name, max_preset_name_bytes) ||
                !storable_text(s.source, max_slot_source_bytes));
        last = s.letter;
        plays = plays || s.letter == bank.playing;
        partner = partner || (bank.partner == s.letter && s.letter != bank.playing);
        reference = reference || s.reference;
        no_filter = no_filter || none;
    }
    damaged(!plays || partner != (count > 1) || bank.partner.has_value() != partner);
    damaged(count == 1 && (bank.match_levels || bank.match_timing));
}
// And with their filters, as the writer has them or a reader has read them.
void check_bank(const HostBank& bank, bool validated) {
    check_slots(bank, bank.slots, -std::numeric_limits<double>::infinity());
    for (const auto& s : bank.slots) {
        const bool list = s.kind == HostSlotHead::Kind::list;
        if ((s.filter != nullptr) != (s.kind == HostSlotHead::Kind::filter) ||
            (s.list != nullptr) != list || (list && s.entry >= s.list->size()) ||
            (!s.loudness.empty() && s.loudness.size() != (list       ? s.list->size()
                                                          : s.filter ? 1U
                                                                     : 0U)))
            throw std::invalid_argument(damaged_bank);
        if (list)
            check_host_list(*s.list, false, validated);
        else if (s.filter && !validated)
            validate_configuration(*s.filter);
    }
}
void check_outputs(const std::vector<HostOutputSettings>& outputs) {
    if (outputs.empty() || outputs.size() > max_host_outputs)
        throw std::invalid_argument(damaged_outputs);
    for (const auto& o : outputs)
        if (!storable_text(o.name, max_output_name_bytes) || !std::isfinite(o.trim_db) ||
            o.trim_db < min_output_trim_db || o.trim_db > 0 || !std::isfinite(o.delay_ms) ||
            o.delay_ms < 0 || o.delay_ms > max_output_delay_ms)
            throw std::invalid_argument(damaged_outputs);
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
    // Version 7: Writer::packed()'s samples, a small piece at a time.
    void packed(std::vector<float>& out, std::size_t n, Packing packing) {
        const auto scale = packed_scale(packing);
        const auto width = packed_sample_bytes(packing);
        const int unused = static_cast<int>(32 - 8 * width);
        out.resize(n);
        std::array<std::byte, 12288> piece; // Whole samples of either width.
        for (std::size_t done = 0; done < n;) {
            const auto some = std::min(n - done, piece.size() / width);
            const auto bytes = std::span(piece).first(some * width);
            take(bytes);
            for (std::size_t i = 0; i < some; ++i) {
                std::uint32_t whole = 0;
                for (std::size_t b = 0; b < width; ++b)
                    whole |= std::to_integer<std::uint32_t>(bytes[i * width + b]) << (8 * b);
                // The sign bit to the top and back.
                const auto value = static_cast<std::int32_t>(whole << unused) >> unused;
                out[done + i] = static_cast<float>(value) / scale;
            }
            done += some;
        }
        std::array<std::byte, 4> padding{};
        const auto rest = std::span(padding).first((4 - n * width % 4) % 4);
        take(rest);
        if (std::ranges::any_of(rest, [](std::byte b) { return b != std::byte{}; }))
            throw std::invalid_argument(damaged_filter);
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
// The words of one filter record, saturating; `packs` for version 7's, whose
// loudness is three words more.
std::size_t filter_words(const Configuration& c, bool packs = false) noexcept {
    // Rate, channels, mask; the delay counts and delays; the path count.
    std::size_t words = 4 + 1 + 1 + 1 + (packs ? 3 : 0);
    words = add(add(words, c.input_delays.size()), c.output_delays.size());
    for (const auto& p : c.paths) {
        // The impulse's length and samples; each route list's count, and a
        // channel and a gain per route.
        words = add(words, packs ? 4 : 3); // And version 7's packing.
        words = add(words, packs ? packed_words(p.impulse.size(), packing_of(p.impulse))
                                 : p.impulse.size());
        words = add(add(words, p.inputs.size()), p.inputs.size());
        words = add(add(words, p.outputs.size()), p.outputs.size());
    }
    return words;
}
// The words of a list entry's position, kind and label (EDGE-1).
std::size_t entry_words(const HostListEntry& e) noexcept {
    return 2 + name_words(e.label.size());
}
std::size_t list_words(const HostList& list, bool packs = false) noexcept {
    std::size_t words = 1; // The entry count.
    for (const auto& e : list)
        words = add(add(words, entry_words(e)), e.filter ? filter_words(*e.filter, packs) : 0);
    return words;
}
// Version 7's slots and output settings: as they are, or `longest`, as many
// words as they can grow to (largest_host_state_size()).
std::size_t slot_words(const HostSlotHead& s, bool longest) noexcept {
    return 8 + name_words(longest ? max_preset_name_bytes : s.name.size()) +
           name_words(longest ? max_slot_source_bytes : s.source.size());
}
std::size_t output_words(std::size_t name) noexcept {
    return name_words(name) + 4 + 1;
}
// The words of version 7 after its settings.
std::size_t version_7_words(const HostStateView& state, bool longest) noexcept {
    std::size_t words = 0, widest = 0;
    const auto slot = [&](const HostSlotHead& head, const Configuration* c, const HostList* list) {
        words = add(words, slot_words(head, longest));
        if (c) {
            words = add(words, filter_words(*c, true));
            widest = std::max(widest, c->output_channels);
        }
        if (list) {
            words = add(words, list_words(*list, true));
            for (const auto& e : *list)
                widest = std::max(widest, e.filter ? e.filter->output_channels : 0);
        }
    };
    if (state.bank)
        for (const auto& s : state.bank->slots)
            slot(s, s.filter.get(), s.list.get());
    else if (state.configuration || state.list)
        slot(plain_slot(state.list != nullptr), state.configuration, state.list);
    if (words)
        words = add(words, 4); // The bank's own.
    if (longest)
        return add(words, 1 + std::max(widest, state.outputs ? state.outputs->size() : 0) *
                                  output_words(max_output_name_bytes));
    if (state.outputs) {
        words = add(words, 1);
        for (const auto& o : *state.outputs)
            words = add(words, output_words(o.name.size()));
    }
    return words;
}
// Count the filter or list once. Space for the name and settings is
// reserved at load time and measured exactly when saving.
std::size_t payload_words(const HostStateView& state, std::uint32_t format) noexcept {
    const std::size_t words = 3; // Magic, version, flags.
    if (format == 7)
        return add(words, version_7_words(state, false));
    if (state.list)
        return add(words, list_words(*state.list));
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
// The bytes encode_host_state() writes for this state in this version's
// layout, with version 8's part when it has one.
std::size_t encoded_size(const HostStateView& state, std::uint32_t format) noexcept {
    auto words = payload_words(state, format);
    const bool wet = says_version_8(state);
    if (format >= 5 || wet)
        words = add(words, name_words(state.preset_name.size()));
    if (state.settings)
        words = add(words, settings_words + (format >= 4 || wet ? 1U : 0U) + (wet ? wet_words : 0));
    return word_bytes(words);
}
// The layout encode_host_state() writes for this state: the one its contents
// need, or version 7's for a filter or list that fits only packed (EDGE-12). So
// a filter a bank held can still be saved once nothing else is left of it.
std::uint32_t state_layout(const HostStateView& state) noexcept {
    const auto format = version_for_contents(state);
    return format < 7 && encoded_size(state, format) > max_host_state_bytes &&
                   encoded_size(state, 7) <= max_host_state_bytes
               ? 7
               : format;
}
} // namespace
std::size_t encoded_host_state_size(const HostStateView& state) noexcept {
    return encoded_size(state, state_layout(state));
}
std::size_t largest_host_state_size(const HostStateView& state) noexcept {
    // Magic, version, flags; the room kept for a preset name and the settings
    // (PLUG-13), as for an earlier version; the rest.
    return word_bytes(add(3 + host_settings_room_bytes / 4, version_7_words(state, true)));
}
HostStateView view_of(const HostState& state) noexcept {
    HostStateView view{state.configuration ? &*state.configuration : nullptr,
                       state.bypass,
                       state.failed,
                       state.settings,
                       state.preset_name,
                       state.list.get(),
                       state.bank ? state.validated_bank.lock() == state.bank
                                  : state.list && state.validated_list.lock() == state.list};
    view.bank = state.bank.get();
    view.outputs = state.outputs ? &*state.outputs : nullptr;
    view.never_unfiltered = state.never_unfiltered;
    return view;
}
std::size_t encoded_host_state_size(const HostState& state) noexcept {
    return encoded_host_state_size(view_of(state));
}
std::vector<std::byte> encode_host_state(const HostState& state) {
    return encode_host_state(view_of(state));
}
static bool storable(const auto& check) {
    try {
        check();
        return true;
    } catch (const std::logic_error&) { // Also the engine's limits (std::length_error).
        return false;
    }
}
bool storable_host_list(const HostList& list, bool validated) {
    return storable([&] { check_host_list(list, false, validated); });
}
bool storable_host_bank(const HostBank& bank, bool validated) {
    return storable([&] { check_bank(bank, validated); });
}
Advice host_state_size_error(const HostState& state) {
    return host_state_size_error(view_of(state));
}
Advice host_state_size_error(const HostStateView& state) {
    if (says_version_7(state)) {
        const auto largest = largest_host_state_size(state);
        if (largest <= max_host_state_bytes)
            return {};
        const bool several = state.bank && state.bank->slots.size() > 1;
        const bool list = !several && (state.bank ? state.bank->slots.front().list != nullptr
                                                  : state.list != nullptr);
        return {.problem = std::string(several ? "the filters are too large to save together: they "
                                                 "and their names and output settings"
                                       : list  ? "the list is too large to save: the entries it "
                                                 "keeps, its name and output settings"
                                               : "the filter is too large to save: it and its name "
                                                 "and output settings") +
                           " could take " + std::to_string(largest) + " bytes",
                .cause = "Projects and presets hold at most " +
                         std::to_string(max_host_state_bytes) +
                         " bytes (64 MiB) of Convolver's data, counted with every name at its "
                         "longest and settings for every output, so that a later change of either "
                         "can always be saved.",
                .fix = several ? "Remove one of the filters, or shorten their impulse responses."
                       : list  ? "Choose a smaller list, or one of its filters on its own."
                               : "Shorten the impulse responses (most of a long one's end is "
                                 "usually silence) or use fewer of them.",
                .note = "Plug-ins refuse it so that a project never holds a filter it cannot "
                        "save; the convolver command-line tool can still render with it."};
    }
    // PLUG-13: a fixed room for the settings is kept whether or not the
    // state holds them yet, so a filter accepted at default settings still
    // saves once a VST3 setting changes (jrp's review of 276c7dc), now and
    // after later settings are added.
    auto words = payload_words(state, version_for_contents(state));
    if (state.configuration || state.list)
        words = add(words, host_settings_room_bytes / 4);
    const auto size = word_bytes(words);
    if (size <= max_host_state_bytes || largest_host_state_size(state) <= max_host_state_bytes)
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
    return {
        .problem =
            std::string(state.list ? "the list is too large to save: the samples of the entries "
                                     "it keeps, "
                                   : "the filter is too large to save: its ") +
            std::to_string(n) + " samples" + (state.list ? "," : "") + " would take " +
            std::to_string(size) + " bytes",
        .cause =
            "Projects and presets hold at most " + std::to_string(max_host_state_bytes) +
            " bytes (64 MiB) of Convolver's data, with " +
            std::to_string(host_settings_room_bytes) +
            " bytes kept for the plug-in's settings and a preset name: just under " +
            std::to_string(limit_samples) + " samples of all the impulse responses together." +
            (earlier_could_save
                 ? " Earlier versions kept less room, so a project or preset they saved within "
                   "960 samples of their own limit no longer opens."
                 : ""),
        .fix = state.list
                   ? "Choose a smaller list, or one of its filters on its own: a list keeps every "
                     "entry that suits a rate it names and a supported channel count, "
                     "and saves them all with the project."
                   : "Shorten the impulse responses (most of a long one's end is usually "
                     "silence) or use fewer of them.",
        .note = "Plug-ins refuse it so that a project never holds a filter it cannot save; the "
                "convolver command-line tool can still render with it."};
}
void encode_host_state(const HostStateView& state, const HostStateWrite& write) {
    if (state.configuration && !state.validated)
        validate_configuration(*state.configuration);
    if (state.failed && state.configuration)
        throw std::invalid_argument("a failed load holds no filter");
    if (state.list)
        check_host_list(*state.list, state.configuration != nullptr || state.failed,
                        state.validated);
    if (state.bank) {
        if (state.configuration || state.list || state.failed)
            throw std::invalid_argument(damaged_bank);
        check_bank(*state.bank, state.validated);
    }
    if (state.outputs)
        check_outputs(*state.outputs);
    if (!state.preset_name.empty() && !storable_preset_name(state.preset_name))
        throw std::invalid_argument("the preset name cannot be saved");
    if (state.settings)
        check_settings(*state.settings);
    // Refused before anything is written.
    const auto size = encoded_host_state_size(state);
    if (size > max_host_state_bytes)
        throw std::length_error("host state exceeds limit");
    Writer w{write};
    const auto format = state_layout(state);
    const bool wet = says_version_8(state);
    w.word(magic);
    w.word(wet ? 8 : format);
    const bool slots = state.bank || state.configuration || state.list;
    w.word((state.bypass ? 2U : 0U) | (state.failed ? 4U : 0U) |
           ((format >= 5 || wet) && state.settings ? settings_flag : 0U) | (wet ? wet_flag : 0U) |
           (format < 7
                ? (state.configuration ? 1U : 0U) | (state.list ? list_flag : 0U)
                : (slots ? slots_flag : 0U) | (state.outputs ? outputs_flag : 0U) |
                      (state.never_unfiltered ? never_unfiltered_recorded : 0U) |
                      (state.never_unfiltered.value_or(false) ? never_unfiltered_ticked : 0U)));
    if (format >= 5 || wet)
        w.text(state.preset_name);
    if (state.settings) {
        w.number(state.settings->gain_db);
        w.number(state.settings->mix);
        w.word(state.settings->latency);
        if (format >= 4 || wet)
            w.word(static_cast<std::size_t>(state.settings->gain_mode));
        if (wet) {
            w.word((state.settings->match_loudness ? 1U : 0U) |
                   (state.settings->report_filter_delay ? 2U : 0U));
            w.number(state.settings->width);
        }
    }
    const auto list = [&](const HostList& entries, const std::vector<HostLoudness>* loudness) {
        w.word(entries.size());
        for (std::size_t i = 0; i < entries.size(); ++i) {
            const auto& e = entries[i];
            w.word(e.position);
            w.word((e.sound_file ? 1U : 0U) | (e.ambisonic ? 2U : 0U));
            w.text(e.label);
            if (loudness)
                w.loudness(loudness->empty() ? HostLoudness{} : (*loudness)[i]);
            w.filter(*e.filter, loudness != nullptr);
        }
    };
    if (format < 7) {
        if (state.list)
            list(*state.list, nullptr);
        if (state.configuration)
            w.filter(*state.configuration);
    } else {
        // One filter or list on its own is slot A.
        const HostBankHead alone;
        const HostBankHead& bank = state.bank ? *state.bank : alone;
        if (slots) {
            w.word(state.bank ? state.bank->slots.size() : 1);
            w.word(bank.playing);
            w.word(bank.partner.value_or(no_partner));
            w.word((bank.match_levels ? 1U : 0U) | (bank.match_timing ? 2U : 0U) |
                   (bank.delays_known ? 4U : 0U));
        }
        if (state.bank)
            for (const auto& s : state.bank->slots)
                w.slot(s, bank.delays_known);
        else if (slots)
            w.slot(plain_slot(state.list != nullptr), false);
        if (state.outputs) {
            w.word(state.outputs->size());
            for (const auto& o : *state.outputs) {
                w.text(o.name);
                w.number(o.trim_db);
                w.number(o.delay_ms);
                w.word((o.inverted ? 1U : 0U) | (o.muted ? 2U : 0U));
            }
        }
        const std::vector<HostLoudness> not_measured;
        const auto filter = [&](const Configuration& c, const std::vector<HostLoudness>& l) {
            w.loudness(l.empty() ? HostLoudness{} : l.front());
            w.filter(c, true);
        };
        if (state.bank) {
            for (const auto& s : state.bank->slots) {
                if (s.list)
                    list(*s.list, &s.loudness);
                else if (s.filter)
                    filter(*s.filter, s.loudness);
            }
        } else if (state.list)
            list(*state.list, &not_measured);
        else if (state.configuration)
            filter(*state.configuration, not_measured);
    }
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
// Version 7's bank and slots, without their filters.
void read_slots(Reader& r, HostStateHeader& header) {
    const auto count = r.word();
    HostBankHead bank;
    bank.playing = r.word();
    const auto partner = r.word();
    if (partner != no_partner)
        bank.partner = partner;
    const auto matching = r.word();
    if (count < 1 || count > max_bank_slots || matching > 7)
        throw std::invalid_argument(damaged_bank);
    bank.match_levels = (matching & 1) != 0;
    bank.match_timing = (matching & 2) != 0;
    bank.delays_known = (matching & 4) != 0;
    std::vector<HostSlotHead> slots(count);
    for (auto& s : slots) {
        s.letter = r.word();
        const auto kind = r.word();
        const auto marks = r.word();
        if (kind < 1 || kind > 3 || marks > 3)
            throw std::invalid_argument(damaged_bank);
        s.kind = static_cast<HostSlotHead::Kind>(kind);
        s.reference = (marks & 1) != 0;
        s.preset_name = (marks & 2) != 0;
        s.entry = r.word();
        s.offset_db = r.number();
        s.delay_ms = r.number();
        if (!bank.delays_known && std::signbit(s.delay_ms))
            throw std::invalid_argument(damaged_bank); // Zero, not negative zero.
        s.name = r.text(max_preset_name_bytes, damaged_bank);
        s.source = r.text(max_slot_source_bytes, damaged_bank);
    }
    check_slots(bank, slots, min_slot_offset_db);
    header.bank = bank;
    header.slots = std::move(slots);
}
std::vector<HostOutputSettings> read_outputs(Reader& r) {
    // Each output takes at least its name's length, two doubles and a word.
    std::vector<HostOutputSettings> outputs(r.count(max_host_outputs, 24));
    for (auto& o : outputs) {
        o.name = r.text(max_output_name_bytes, damaged_outputs);
        o.trim_db = r.number();
        o.delay_ms = r.number();
        const auto flags = r.word();
        if (flags > 3)
            throw std::invalid_argument(damaged_outputs);
        o.inverted = (flags & 1) != 0;
        o.muted = (flags & 2) != 0;
    }
    check_outputs(outputs);
    return outputs;
}
// Whether a bank is one filter whose slot says nothing an earlier version
// could not, its loudness aside.
template <class Slot> bool plain(const HostBankHead& bank, const std::vector<Slot>& slots) {
    const HostSlotHead& s = slots.front();
    return slots.size() == 1 && bank == HostBankHead{} &&
           s == plain_slot(s.kind == HostSlotHead::Kind::list);
}
// EDGE-4: what a processor holds: one filter, or two to compare.
template <class Slots> bool played(const Slots& slots) noexcept {
    return std::size(slots) <= 2;
}
// Everything before the filter, or version 7's output settings, for both
// decoders.
HostStateHeader read_header(Reader& r, HostBanks banks) {
    constexpr auto version = plugin_state_version;
    if (r.word() != magic)
        throw std::invalid_argument("it was not saved by Convolver");
    const auto format = r.word();
    if (format > version)
        throw detail::AdvisedError<NewerHostState>(
            {.problem = "it was saved by a newer version of Convolver (state version " +
                        std::to_string(format) + "; this version reads versions 1 to " +
                        std::to_string(version) + ")",
             .fix = "Update Convolver to load it, or make the preset again from its .cfg with this "
                    "version's convolver-preset."});
    if (format < 1)
        throw std::invalid_argument("its version number, " + std::to_string(format) +
                                    ", is not one Convolver writes");
    auto flags = r.word();
    // Version 2 only ever marks a failed load (flag 4); a failed load never
    // holds a filter. Versions 3 to 5 may mark one or not; only versions 5
    // and 6 have flag 8 (the settings follow). Version 6 always has flag 16
    // (a list follows), never with a filter or a failed load. Version 7 has
    // neither 1 nor 16, always one of its own, and ticks only what it records.
    // Version 8 always has flags 8 and 512, with those of a version 7 state or
    // of an earlier one.
    constexpr auto version_7_own = slots_flag | outputs_flag | never_unfiltered_recorded;
    const bool wet = format == 8;
    if (wet) {
        if ((flags & (settings_flag | wet_flag)) != (settings_flag | wet_flag))
            throw std::invalid_argument("its record of what it holds is damaged");
        flags &= ~wet_flag;
    }
    if (format == 7 || (wet && (flags & version_7_own))) {
        if ((flags & ~version_7_flags) != 0 || (flags & version_7_own) == 0 ||
            ((flags & slots_flag) && (flags & 4)) ||
            ((flags & never_unfiltered_ticked) && !(flags & never_unfiltered_recorded)))
            throw std::invalid_argument("its record of what it holds is damaged");
    } else if (flags > (format == 1  ? 3U
                        : format < 5 ? 7U
                        : format < 6 ? 15U
                                     : 31U) ||
               (flags & 5) == 5 || (format == 2 && !(flags & 4)) ||
               ((flags & list_flag) && (flags & 5) != 0) ||
               (format == 6 && (flags & list_flag) == 0))
        throw std::invalid_argument("its record of what it holds is damaged");
    HostStateHeader header;
    header.filter = (flags & 1) != 0;
    header.bypass = (flags & 2) != 0;
    header.failed = (flags & 4) != 0;
    header.list = (flags & list_flag) != 0;
    if (format >= 5) {
        auto name = r.text(max_preset_name_bytes, "its preset name is damaged");
        // Version 5 is written only for a name, and only a storable one;
        // versions 6 to 8 for what else they hold, named or not.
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
        if (wet) {
            const auto ticked = r.word();
            settings.match_loudness = (ticked & 1) != 0;
            settings.report_filter_delay = (ticked & 2) != 0;
            settings.width = r.number();
            // Version 8 is written only for one not at its default.
            if (ticked > 3 || (ticked == 0 && settings.width == 1))
                throw std::invalid_argument(damaged_settings);
        }
        check_settings(settings);
        header.settings = settings;
    }
    if (format < 7)
        return header;
    header.outputs = (flags & outputs_flag) != 0;
    if (flags & never_unfiltered_recorded)
        header.never_unfiltered = (flags & never_unfiltered_ticked) != 0;
    if (flags & slots_flag)
        read_slots(r, header);
    if (banks == HostBanks::refuse && !played(header.slots)) // Before a filter is read.
        throw detail::AdvisedError<NewerHostState>(detail::newer_bank());
    return header;
}
} // namespace
HostStateHeader decode_host_state_header(std::span<const std::byte> start, std::size_t size,
                                         HostBanks banks) {
    if (size > max_host_state_bytes)
        throw std::length_error(too_large());
    if (start.size() > size)
        throw std::invalid_argument("host state header beyond the state");
    Reader r{start.first(std::min(start.size(), host_state_header_bytes))};
    auto header = read_header(r, banks);
    // With no filter the state ends with its header, as decode_host_state()
    // requires.
    const auto read = std::min(start.size(), host_state_header_bytes) - r.left;
    if (!header.filter && !header.list && !header.bank && !header.outputs && read != size)
        throw std::invalid_argument(more_than_needed);
    return header;
}
namespace {
HostLoudness read_loudness(Reader& r) {
    const auto state = r.word();
    const HostLoudness l{static_cast<HostLoudness::State>(std::min(state, 3U)), r.number()};
    // Zero, and not negative zero, unless it was measured.
    if (state > 2 || (state == 1 ? !(l.db >= min_loudness_db && l.db <= max_loudness_db)
                                 : std::bit_cast<std::uint64_t>(l.db) != 0))
        throw std::invalid_argument(damaged_bank);
    return l;
}
// An impulse as version 7 stores it: its length, its packing, its samples.
void read_packed(Reader& r, std::vector<float>& impulse) {
    const std::size_t n = r.word();
    const auto packing = r.word();
    if (packing > static_cast<std::uint32_t>(Packing::int24))
        throw std::invalid_argument(damaged_filter);
    const auto p = static_cast<Packing>(packing);
    // Before anything is allocated.
    if (packed_words(n, p) > r.left / 4)
        throw detail::AdvisedError<std::invalid_argument>(detail::state_cut_short());
    if (p == Packing::floats)
        r.samples(impulse, n);
    else
        r.packed(impulse, n, p);
}
Configuration read_filter(Reader& r, bool packs = false) {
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
        if (packs)
            read_packed(r, p.impulse);
        else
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
// A list from its entry count on; `loudness` for version 7, one an entry.
std::shared_ptr<const HostList> read_list(Reader& r, std::vector<HostLoudness>* loudness) {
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
        if (loudness)
            loudness->push_back(read_loudness(r));
        e.filter = std::make_shared<const Configuration>(read_filter(r, loudness != nullptr));
        list.push_back(std::move(e));
    }
    check_host_list(list, false, true); // read_filter() validated each.
    return std::make_shared<const HostList>(std::move(list));
}
// Whether a bank is one filter that says nothing about itself, which
// HostState holds as its configuration or list.
bool plain(const HostBank& bank) {
    return plain(bank, bank.slots) &&
           std::ranges::all_of(bank.slots.front().loudness,
                               [](const HostLoudness& l) { return l == HostLoudness{}; });
}
void read_version_7(Reader& r, HostStateHeader& header, HostState& state) {
    state.never_unfiltered = header.never_unfiltered;
    if (header.outputs)
        state.outputs = read_outputs(r);
    if (!header.bank)
        return;
    HostBank bank;
    static_cast<HostBankHead&>(bank) = *header.bank;
    std::shared_ptr<Configuration> last;
    for (auto& head : header.slots) {
        HostSlot s;
        static_cast<HostSlotHead&>(s) = std::move(head);
        if (s.kind == HostSlotHead::Kind::filter) {
            s.loudness.push_back(read_loudness(r));
            s.filter = last = std::make_shared<Configuration>(read_filter(r, true));
        } else if (s.kind == HostSlotHead::Kind::list)
            s.list = read_list(r, &s.loudness);
        bank.slots.push_back(std::move(s));
    }
    check_bank(bank, true); // read_filter() validated each.
    if (!plain(bank)) {
        state.bank = std::make_shared<const HostBank>(std::move(bank));
        state.validated_bank = state.bank;
    } else if (last)
        state.configuration = std::move(*last);
    else
        state.list = bank.slots.front().list;
}
HostState decode(Reader& r, HostBanks banks) {
    auto header = read_header(r, banks);
    HostState state;
    state.bypass = header.bypass;
    state.failed = header.failed;
    state.settings = header.settings;
    state.preset_name = std::move(header.preset_name);
    if (header.list)
        state.list = read_list(r, nullptr);
    if (header.filter)
        state.configuration = read_filter(r);
    read_version_7(r, header, state); // Nothing for an earlier version.
    if (r.left)
        throw std::invalid_argument(more_than_needed);
    state.validated_list = state.list; // read_filter() validated each filter.
    return state;
}
} // namespace
bool plays_bank(const HostBank& bank) noexcept {
    return played(bank.slots);
}
HostState decode_host_state(std::span<const std::byte> bytes, HostBanks banks) {
    if (bytes.size() > max_host_state_bytes)
        throw std::length_error(too_large());
    Reader r{bytes};
    return decode(r, banks);
}
HostState decode_host_state(std::size_t size, const HostStateRead& read, HostBanks banks) {
    if (size > max_host_state_bytes)
        throw std::length_error(too_large());
    Reader r{{}, &read, size};
    return decode(r, banks);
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
        return std::ranges::equal(x, y, [&](const Route& r, const Route& t) {
            return r.channel == t.channel && same_floats(r.gain, t.gain);
        });
    };
    return a.sample_rate == b.sample_rate && a.input_channels == b.input_channels &&
           a.output_channels == b.output_channels && a.channel_mask == b.channel_mask &&
           a.input_delays == b.input_delays && a.output_delays == b.output_delays &&
           std::ranges::equal(a.paths, b.paths, [&](const FilterPath& x, const FilterPath& y) {
               return same_samples(x.impulse, y.impulse) && same_routes(x.inputs, y.inputs) &&
                      same_routes(x.outputs, y.outputs);
           });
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
    return !name.empty() && storable_text(name, max_preset_name_bytes);
}

std::string slot_source_name(std::string_view name) {
    if (name.empty() || !detail::valid_utf8(name))
        return {};
    static_assert(max_slot_source_bytes == max_list_label_bytes);
    auto source = list_label(name);
    std::ranges::replace_if(source, control_character, ' ');
    return source;
}
} // namespace convolver
