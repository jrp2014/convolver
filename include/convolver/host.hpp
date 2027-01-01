// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/advice.hpp"
#include "convolver/engine.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// The plug-ins' host layer (Convolver::host). REL-19: not installed with the
// library, and not a library API: it changes with the plug-ins, in any
// version. The installed library is engine.hpp, io.hpp and inspection.hpp.
namespace convolver {
// PLUG-10: the settings every adapter offers as host parameters
// (docs/develop/plugin-contract.md#settings). The defaults leave the sound as
// it was before the settings existed.
inline constexpr double min_gain_db = -100, max_gain_db = 24; // jrp, 25 October 2026.
// The latencies adapters offer, in frames: HostProcessor's and the engine's
// latency (the CLI's --block-size). Larger can use less processor time.
// jrp, 25 October 2026: powers of two from 64 to 4096; 7 November 2026
// (PERF-2): zero latency added first, and the default.
inline constexpr std::array<std::size_t, 8> host_latencies{0, 64, 128, 256, 512, 1024, 2048, 4096};
inline constexpr std::size_t default_host_latency = 0;
// PLUG-10: which gain plays. Manual plays the Gain setting; Estimated and
// Clip-safe play the filter's own figure from estimate_attenuation() (its
// noise estimate and its no-clipping bound), computed when the filter is
// accepted, and leave the Gain setting as it is. Saved as these numbers
// (VST3 state version 4, the Audio Unit's parameter 1002 and LV2's
// gain_mode port; jrp, 12 November 2026).
enum class GainMode : std::uint8_t { set = 0, estimate = 1, no_clipping = 2 };
inline constexpr std::size_t gain_mode_count = 3;
struct HostSettings {
    // The filtered signal's gain in decibels, within min_gain_db and
    // max_gain_db (clamped there by HostProcessor).
    double gain_db = 0;
    // The share of the filtered signal, 0 to 1; the rest is the input delayed
    // by the latency. Ignored (always 1) when there is no dry signal
    // (dry_signal(): the filter's input and output counts differ, or not
    // every output is fed by its own input, or the host's counts differ, or a
    // load failed and no filter is kept, or the filter kept does not suit the
    // host), as for bypass.
    // Clamped to 0..1.
    double mix = 1;
    // The latency in frames, one of host_latencies. Unlike gain and mix it
    // cannot change while a processor runs: it is the block size the
    // processor is built with.
    std::size_t latency = default_host_latency;
    // Which gain plays (GainMode); gain_db keeps the Set value meanwhile.
    GainMode gain_mode = GainMode::set;
    // EDGE-14: in Manual, a sound file used directly plays as loud as what
    // goes in (match_loudness_db()), with Gain on top of that.
    bool match_loudness = false;
    // EDGE-26: the stereo width of the filtered signal, 0 (both outputs the
    // same) to 2, for a filter with two inputs, two outputs and a dry signal;
    // 1 for any other and where unfiltered sound may not play. Exactly 1 is
    // not calculated at all. Clamped to 0..max_width.
    double width = 1;
    // EDGE-13: the host is told the filter's own delay beside the latency, and
    // the dry signal is as late (FilterDelay). Fixed while a processor runs,
    // like the latency.
    bool report_filter_delay = false;
    bool operator==(const HostSettings&) const = default;
};
inline constexpr double max_width = 2;

// EDGE-20: what one output plays after the filter, Gain, Mix and bypass: a
// delay in whole frames and one factor from -1 to 1, which is trim, polarity,
// mute and solo together, so nothing here makes an output louder.
struct HostOutputPlay {
    double gain = 1;
    std::size_t delay = 0;
    bool operator==(const HostOutputPlay&) const = default;
};

// PLUG-10: the gains in decibels that Estimated and Clip-safe play for a
// filter: estimate_attenuation()'s noise_attenuation_db and
// worst_case_attenuation_db, applied as they are (never clamped to the Gain
// range). 0 dB for what plays without a filter (identity or silence).
// HostFilter finds both when it accepts a filter (PLUG-87: the estimate in
// closed form, so it takes about as long as the bound). The bound is absent
// only when it exceeds the largest float, as the CLI's --gain-db no-clip
// refuses; the estimate only when the noise peaks beyond the largest float
// (estimate_failed), as --gain-db auto refuses. The noise peak is never above
// the bound, so a filter whose estimate failed has no bound either (FFT-5),
// and plays silence in either mode.
struct FilterGains {
    std::optional<double> estimate_db = 0.0;
    std::optional<double> no_clipping_db = 0.0;
    bool estimate_failed = false;
    // DIAG-31: the bound is far above what music makes through the filter,
    // as for a long reverb, so Clip-safe plays it far too quietly and the
    // window, log and report say so (bound_far_above_music()).
    bool bound_far_above_music = false;
    // EDGE-14: how much louder than its input a sound file used directly plays
    // pink noise, K-weighted from 20 Hz to 20 kHz (pink_level_db(), against
    // the same inputs unfiltered). Absent for a .cfg, which plays as it was
    // designed, for a silent filter and without one.
    std::optional<double> level_db = std::nullopt;
    bool operator==(const FilterGains&) const = default;
};
// EDGE-14: what Match loudness adds to Gain for this filter: enough to play it
// as loud as its input, at most max_match_db; 0 for one it does not match.
inline constexpr double max_match_db = 24;
double match_loudness_db(const FilterGains&) noexcept;
// EDGE-14: whether `c` is routed as a sound file used directly is: each channel
// to itself, or four as true stereo, undelayed. What a saved filter tells of
// the file it came from; a .cfg that does no more is the same filter.
bool plays_a_sound_file(const Configuration& c) noexcept;
// EDGE-13: the delay a filter has at every frequency and on every route, for
// one whose responses mirror about their middle (linear phase), or why it has
// none (docs/develop/plugin-contract.md#report-filter-delay).
struct FilterDelay {
    enum class Kind : std::uint8_t {
        no_filter,      // None.
        silent,         // It plays nothing that could be late.
        shared,         // `frames` on every route.
        uneven,         // Some response does not mirror about its middle.
        routes_differ,  // Each has one, but not at the same time.
        filters_differ, // Two compared have each their own.
        too_long,       // Past max_slot_delay_ms.
    };
    Kind kind = Kind::no_filter;
    std::size_t frames = 0;  // Only when shared; half a sample is left out.
    std::size_t loudest = 0; // When the loudest sample of any route comes.
    // What the host is told, when it is.
    std::size_t reported() const noexcept {
        return kind == Kind::shared ? frames : 0;
    }
    bool operator==(const FilterDelay&) const = default;
};
// Reads every tap and transforms them: not for the audio thread.
FilterDelay filter_delay(const Configuration&);
// PLUG-52, DIAG-31: whether a filter's bound (`peak`, the largest sum of
// absolute taps) is more than 21 dB over its gain for steady noise (`noise`),
// which kernel_sums() finds in its pass over the taps. The estimate's
// noise peaks about 9 dB over that gain, so this is about 12 dB between the
// estimate and the bound. A 2 s reverb at unity energy: bound +42.5 dB,
// Estimated -8.9 dB.
bool bound_far_above_music(double peak, double noise) noexcept;
// Control thread: the figures for this filter. Never throws for a figure it
// cannot compute: that figure is absent.
FilterGains filter_gains(const Configuration&);
// The gain in decibels that plays under `settings` with these figures: the
// Gain setting (clamped to its range) in Manual mode, with
// match_loudness_db() added while that is on; the filter's figure
// otherwise; absent when the filter plays silence.
std::optional<double> applied_gain_db(const HostSettings&, const FilterGains&) noexcept;
const char* gain_mode_name(GainMode) noexcept; // "Manual", "Estimated", "Clip-safe".
// DIAG-28 (jrp, 4 December 2026): the Gain mode parameter's value names, as
// hosts and the windows list them: "Manual", "Auto (Estimated)", "Clip-safe
// (Static)". The log and messages keep gain_mode_name().
const char* gain_mode_label(GainMode) noexcept;

// EDGE-1: one entry of a configuration list a plug-in keeps whole, so that
// each host start chooses the entry that suits the host's rate and channel
// counts again, with the original files gone (the list's import keeps each
// entry that wins for some rate it lists and a supported plug-in layout).
struct HostListEntry {
    // Its place among the filters the list names, counted from 1 into nested
    // lists in reading order, so the window and log can tell apart entries
    // with the same name. Strictly increasing along a HostList.
    std::uint32_t position = 0;
    // A sound file used directly rather than a .cfg: its default routings
    // (mono on each channel, four channels as true stereo) are worked out at
    // each start, from `filter` as read, one path per channel.
    bool sound_file = false;
    // Its header marks it as Ambisonics B-format, which never plays as true
    // stereo (EDGE-3). Only with sound_file.
    bool ambisonic = false;
    // The entry's file name with its extension, with as many of its folders
    // as tell it from another entry's file of the same name (PLUG-91): UTF-8,
    // 1 to max_list_label_bytes bytes.
    std::string label;
    // As read, immutable and shared; never null.
    std::shared_ptr<const Configuration> filter;
};
// The entries in list order: 2 to max_list_entries of them (a list whose
// import keeps one entry is kept as that filter alone).
using HostList = std::vector<HostListEntry>;
inline constexpr std::size_t max_list_entries = 256;     // jrp, 7 December 2026.
inline constexpr std::size_t max_list_label_bytes = 255; // jrp, 7 December 2026.
// List import defaults to the VST3 and AU bus limit (checked in host.cpp).
// LV2 and PipeWire use the largest fixed layout instead.
inline constexpr std::size_t host_list_channels = 16;
// `name` cut to at most max_list_label_bytes at a UTF-8 character boundary,
// or "entry" when nothing of it is left, so a label is never a reason to
// refuse a list.
std::string list_label(std::string_view name);

// EDGE-4, EDGE-20, EDGE-12 (jrp, 26 December 2026): what version 7 of the
// state adds: up to eight filters (slots A to H), the output settings, and
// "Never play unfiltered sound" (docs/develop/plugin-state-format.md#version-7).
inline constexpr std::size_t max_bank_slots = 8;
inline constexpr std::size_t max_slot_source_bytes = 255;
inline constexpr double min_slot_offset_db = -200, max_slot_delay_ms = 2000;
inline constexpr double min_loudness_db = -100, max_loudness_db = 200;
inline constexpr std::size_t max_host_outputs = 256, max_output_name_bytes = 64;
inline constexpr double min_output_trim_db = -24, max_output_delay_ms = 50;
// A filter's loudness for level matching, as the filter is stored. The writer
// records one below the range as silent and one above it (or not a number) as
// not measured, so a figure never makes a filter impossible to save.
struct HostLoudness {
    enum class State : std::uint8_t { not_measured, measured, silent };
    State state = State::not_measured;
    double db = 0; // Only when measured.
    // Read from a state, whose Convolver may have measured a little differently:
    // never compared with one measured here (HostFilter::compare()).
    bool saved = false;
    bool operator==(const HostLoudness& other) const noexcept {
        return state == other.state && db == other.db;
    }
};
// What a state says about a slot before any filter's samples.
struct HostSlotHead {
    enum class Kind : std::uint8_t { filter = 1, list = 2, no_filter = 3 };
    std::uint32_t letter = 0; // 0 to 7 for A to H.
    Kind kind = Kind::filter;
    bool reference = false;   // The uncorrected reference: at most one slot.
    bool preset_name = false; // `name` is its preset's, not the user's.
    // For a list, which of its entries `delay_ms` was worked out for, counted
    // from 0 (not HostListEntry::position); otherwise 0.
    std::uint32_t entry = 0;
    double offset_db = 0; // Its own offset, kept from a comparison: 0 or less.
    double delay_ms = 0;  // What Match timing delays it by.
    std::string name{};   // Empty, or a storable_preset_name().
    std::string source{}; // Its file's name (slot_source_name()), or empty.
    bool operator==(const HostSlotHead&) const = default;
};
struct HostSlot : HostSlotHead {
    // The one its kind says is there; neither for no_filter.
    std::shared_ptr<const Configuration> filter = nullptr;
    std::shared_ptr<const HostList> list = nullptr;
    // One for the filter, or one for each entry of the list; empty when none
    // was measured.
    std::vector<HostLoudness> loudness{};
};
struct HostBankHead {
    std::uint32_t playing = 0; // The letter that plays.
    // The letter it is compared with; absent exactly when there is one slot.
    std::optional<std::uint32_t> partner = std::nullopt;
    bool match_levels = false, match_timing = false; // Never with one slot.
    // False: the load works each delay out, and a bank says 0 for them all.
    bool delays_known = false;
    // Two are versions of one file, which Auto-Reload read again: the letter of
    // the version before, whose slot both stand for, and that of the version
    // `now`. Never saved: a state holds one of them, in that slot.
    std::optional<std::uint32_t> before = std::nullopt;
    std::uint32_t now = 0; // Only with `before`.
    // Of the two, the one that played last is the one before: what the slot
    // stands for to the host and in a project while another filter plays.
    bool before_chosen = false;
    bool is_version(std::uint32_t letter) const noexcept {
        return before && (letter == *before || letter == now);
    }
    // The letter of the other, which the host cannot reach.
    std::optional<std::uint32_t> hidden_version() const noexcept {
        return before ? std::optional(before_chosen ? now : *before) : std::nullopt;
    }
    // During a blind comparison, the letters called 1 and 2. Never saved.
    std::optional<std::array<std::uint32_t, 2>> blind = std::nullopt;
    bool operator==(const HostBankHead&) const = default;
};
// EDGE-4: the slot, from 0, by which the processor and the host's Filter Slot
// know the filter with `letter`, and the letter of one they know: another only
// where two change places. Of two versions of a file, the one that played last
// has the slot both stand for. In a blind comparison the one called 1 has the first of the
// two slots, so that Filter Slot says no more than the window.
std::uint32_t slot_number(const HostBankHead&, std::uint32_t letter) noexcept;
// Whether the host may choose the filter with `letter`: never the hidden one of
// two versions, and in a blind comparison only one of the two.
bool host_may_choose(const HostBankHead&, std::uint32_t letter) noexcept;
struct HostBank : HostBankHead {
    std::vector<HostSlot> slots{}; // 1 to max_bank_slots, in letter order.
};
// The first letter no slot has, from 0; none for a bank that is full.
std::optional<std::uint32_t> first_free_slot(const std::vector<HostSlot>&) noexcept;
// EDGE-4 (jrp, 26 December 2026): a blind comparison of the two filters held, in
// rounds that each end with the side the user prefers or with none. Only for as
// long as the instance holds the same two: never saved.
struct HostBlind {
    std::array<std::uint32_t, 2> letters{};          // The slots called 1 and 2 in this round.
    std::uint32_t rounds = 0;                        // How many have ended.
    std::array<std::uint32_t, 2> preferred{};        // How often each was, in letter order.
    bool answered = false;                           // This round has ended.
    bool match_levels = false, match_timing = false; // As they were before it.
    // The two settings as they were, as the test ends or a state is saved.
    void put_back(HostBankHead&) const noexcept;
    void put_back(HostBank&) const noexcept;
    bool operator==(const HostBlind&) const = default;
};
// What Reveal says of one: a line short enough for a window, the whole of it with
// the filters' names, and which slots its last round called 1 and 2, `replaced`
// once a file read again took the place of one.
struct HostRevealed {
    static constexpr std::uint32_t replaced = UINT32_MAX;
    std::string line{}, whole{};
    std::array<std::uint32_t, 2> letters{};
    bool operator==(const HostRevealed&) const = default;
};
// One output's settings, applied after the filter (EDGE-20).
struct HostOutputSettings {
    std::string name{}; // At most max_output_name_bytes, or empty.
    double trim_db = 0; // min_output_trim_db to 0.
    double delay_ms = 0;
    bool inverted = false, muted = false;
    bool operator==(const HostOutputSettings&) const = default;
};
// Why these settings, by output number, cannot be used and what to do, naming
// the first output at fault; empty when every value is within its range.
Advice output_settings_error(const std::vector<HostOutputSettings>&);
// EDGE-20: what one instance does with its outputs, by output number and
// whatever filter plays, as the settings describe the speaker wired to each.
struct HostOutputs {
    // Absent until one is first set, or a state brings them; from then on
    // saved, even once all are neutral again (HostState::outputs).
    std::optional<std::vector<HostOutputSettings>> settings = std::nullopt;
    // The outputs soloed, from 0, in order. Never saved.
    std::vector<std::size_t> soloed{};
    // "Never play unfiltered sound": absent, which is off, until it is set or
    // a state records it (HostState::never_unfiltered).
    std::optional<bool> never_unfiltered = std::nullopt;
    // What output `c` plays at `rate`: a delay in whole frames.
    HostOutputPlay play(std::size_t c, int rate) const noexcept;
    bool operator==(const HostOutputs&) const = default;
};
// HostFilter::outputs_note(), and what it is made from.
struct HostOutputsNote {
    std::string text, last;
    // Not read yet: the outputs a load unmuted, by their names then, and
    // whether one turned the protection off or feeds its outputs differently.
    std::vector<std::pair<std::size_t, std::string>> unmuted;
    bool unprotected = false, rerouted = false;
};
// `name` as a slot's source: each control character a space, cut at a UTF-8
// character boundary to max_slot_source_bytes; empty when it is not UTF-8.
std::string slot_source_name(std::string_view name);

// Versioned self-contained host state. All codec calls are control-thread only.
struct HostState {
    // Absent means an empty instance: identity at the host's rate and layout for
    // equal counts, otherwise (or when failed is set) silence.
    std::optional<Configuration> configuration;
    // Saved and applied by the VST3 adapter only. The LV2 and AU adapters leave
    // bypass to the host, as those formats do, and ignore this flag.
    bool bypass = false;
    // A load failed and nothing was accepted, so the instance plays silence;
    // saved so that reopening a project stays silent. Never with a configuration.
    // Encoded as version 2 when nothing below needs a later one.
    bool failed = false;
    // Saved and applied by the VST3 adapter only (VST3-4): the settings its
    // parameters held. Encoded as version 3 whenever present, defaults
    // included (PLUG-35), so a preset saved at the defaults restores them,
    // or as version 4 when the gain mode is not Set (PLUG-10); every state
    // without settings keeps its older version. Absent in
    // older states, presets from convolver-preset and the other formats'
    // states; the Audio Unit and LV2 save their settings as parameters and
    // ports, and ignore these.
    std::optional<HostSettings> settings = std::nullopt;
    // PLUG-53 (jrp, 26 November 2026: one shared field for every format):
    // the preset's own name, which heads the plug-in window in place of the
    // filter file's name. Empty for a filter that came from no named preset.
    // A state with a name is encoded as version 5, which earlier versions of
    // Convolver refuse as newer; every state without one keeps its older
    // version. Only a storable_preset_name() is encoded.
    std::string preset_name{};
    // EDGE-1 (jrp, 7 December 2026): a configuration list kept whole, never
    // with a configuration or failed. Encoded as version 6, which earlier
    // versions refuse as newer; every state without a list keeps its older
    // version. Null for no list.
    std::shared_ptr<const HostList> list = nullptr;
    // PERF-84: the list decode_host_state() read, every filter of which it
    // validated, so that HostFilter::load() and encode_host_state() do not
    // validate them again while `list` is still that list (its entries are
    // immutable). Weak, so that a list put in its place, even at the freed
    // list's address, is validated in full. Never saved.
    std::weak_ptr<const HostList> validated_list{};
    // What only version 7 holds, each written only when there. A bank is never
    // with a configuration, a list or failed. One slot that says nothing an
    // earlier version could not is read as `configuration` or `list`.
    std::shared_ptr<const HostBank> bank = nullptr;
    // Absent, which leaves an instance's settings alone, is not the same as
    // all neutral. 1 to max_host_outputs of them.
    std::optional<std::vector<HostOutputSettings>> outputs = std::nullopt;
    // "Never play unfiltered sound", absent when the state does not say.
    std::optional<bool> never_unfiltered = std::nullopt;
    // As validated_list, for the bank decode_host_state() read.
    std::weak_ptr<const HostBank> validated_bank{};
};
// PERF-26 (jrp's review of 7bd024f): a state to save that borrows its
// filter and name. A plug-in captures what it saves under its lock as a
// HostSnapshot, which shares the filter instead of copying it, and encodes
// this view of it once the lock is released. It has no default, so
// encode_host_state({}) still means an empty HostState.
struct HostStateView {
    HostStateView(const Configuration* configuration_, bool bypass_, bool failed_,
                  std::optional<HostSettings> settings_, std::string_view preset_name_,
                  const HostList* list_ = nullptr, bool validated_ = false) noexcept
        : configuration(configuration_), bypass(bypass_), failed(failed_), settings(settings_),
          preset_name(preset_name_), list(list_), validated(validated_) {}
    const Configuration* configuration; // HostState::configuration
    bool bypass;
    bool failed;
    std::optional<HostSettings> settings;
    std::string_view preset_name;
    const HostList* list; // HostState::list
    // PERF-84: every filter it holds was validated already
    // (HostState::validated_list, HostSnapshot::validated), so
    // encode_host_state() checks only the rest.
    bool validated;
    const HostBank* bank = nullptr;                           // HostState::bank
    const std::vector<HostOutputSettings>* outputs = nullptr; // HostState::outputs
    std::optional<bool> never_unfiltered = std::nullopt;      // HostState::never_unfiltered
};
HostStateView view_of(const HostState&) noexcept;
// What a plug-in saves, taken in one step (HostFilter::snapshot()): the
// filter that plays, shared, with its preset name and the failed flag from
// the same moment; the adapter adds what it saves itself (VST3's bypass and
// settings).
struct HostSnapshot {
    std::shared_ptr<const Configuration> configuration;
    bool bypass = false;
    bool failed = false;
    std::optional<HostSettings> settings = std::nullopt;
    std::string preset_name{};
    std::shared_ptr<const HostList> list = nullptr; // EDGE-1: never with configuration.
    // PERF-84: the filter or list HostFilter::snapshot() took, which it
    // validated when it accepted it, so saving does not validate it again
    // while `configuration` or `list` still holds it. Weak, so that one put
    // in its place, even at a freed one's address, is validated in full.
    std::weak_ptr<const void> validated{};
    // EDGE-20: HostState::outputs and HostState::never_unfiltered.
    std::optional<std::vector<HostOutputSettings>> outputs = std::nullopt;
    std::optional<bool> never_unfiltered = std::nullopt;
    std::shared_ptr<const HostBank> bank = nullptr; // EDGE-4: with neither of the two.
    HostStateView view() const noexcept {
        const void* held = bank   ? static_cast<const void*>(bank.get())
                           : list ? static_cast<const void*>(list.get())
                                  : static_cast<const void*>(configuration.get());
        const auto vouched = validated.lock();
        HostStateView saved{
            configuration.get(),          bypass, failed, settings, preset_name, list.get(),
            held && vouched.get() == held};
        saved.bank = bank.get();
        saved.outputs = outputs ? &*outputs : nullptr;
        saved.never_unfiltered = never_unfiltered;
        return saved;
    }
};
// PLUG-53: at most this many bytes of UTF-8, so the name fits in the room a
// filter's state keeps (host_settings_room_bytes) beside the settings.
inline constexpr std::size_t max_preset_name_bytes = 200;
// Whether `name` can be saved as HostState::preset_name: not empty, at most
// max_preset_name_bytes, valid UTF-8 and without control characters.
bool storable_preset_name(std::string_view name) noexcept;
inline constexpr std::size_t max_host_state_bytes = 64U * 1024 * 1024;
// The newest version of the state the plug-ins and convolver-preset read.
inline constexpr std::uint32_t plugin_state_version = 8;
// Whether a saved state can hold it, as storable_host_list().
bool storable_host_bank(const HostBank&, bool validated = false);
// PLUG-13: the room a filter's state keeps free for the settings, more than
// version 3's 20 bytes so that settings added later (such as PLUG-10's gain
// mode) fit without changing which filters are accepted. PLUG-70 (jrp, 27
// November 2026, before 1.0): 4096 bytes, up from 256, which a preset name
// and the settings had nearly filled, so that later metadata fits without
// refusing filters 1.0 accepts. A filter within 960 samples of the old limit,
// which earlier versions (up to 0.19) accepted, is refused.
inline constexpr std::size_t host_settings_room_bytes = 4096;
// Throws std::length_error when the encoding would exceed max_host_state_bytes
// (encoded_host_state_size()), before allocating it.
std::vector<std::byte> encode_host_state(const HostState&);
std::vector<std::byte> encode_host_state(const HostStateView&);
// PERF-53: the same bytes, written in order through `write` in pieces, so a
// caller can pass them to a stream without holding the whole state: an
// impulse's samples come straight from the filter. Nothing is written
// before the state is checked; `write` may throw to stop.
using HostStateWrite = std::function<void(std::span<const std::byte>)>;
void encode_host_state(const HostStateView&, const HostStateWrite& write);
// PERF-53: the same bytes, into storage of exactly
// encoded_host_state_size() bytes (std::invalid_argument otherwise).
void encode_host_state(const HostStateView&, std::span<std::byte> into);
// PLUG-38: whether two filters are the same in every stored value, each
// float compared by its bits as configuration_identity() hashes it and the
// state stores it, so a signed-zero route gain differs from a positive zero.
bool same_configuration(const Configuration&, const Configuration&) noexcept;
// PLUG-12: the size in bytes encode_host_state() writes for this state,
// counted without encoding or allocating. It may exceed max_host_state_bytes;
// such state cannot be saved (saturates at SIZE_MAX).
std::size_t encoded_host_state_size(const HostState&) noexcept;
std::size_t encoded_host_state_size(const HostStateView&) noexcept;
// PLUG-12: why this state is too large to save and what to change, or empty
// when it fits. HostFilter::load refuses such a filter
// before accepting it, so a plug-in never plays a filter it cannot save, and
// convolver-preset refuses to write it. PLUG-13: a filter fits only with
// host_settings_room_bytes to spare, counted in place of any settings the
// state holds, so changing a VST3 setting never makes an accepted filter
// unsaveable.
// EDGE-12: a filter that fits only with its samples packed is written as
// version 7, so one kept when what was beside it goes can still be saved.
Advice host_state_size_error(const HostState&);
Advice host_state_size_error(const HostStateView&);
// EDGE-4, EDGE-20: the most bytes this state can grow to in version 7 without
// another filter: host_settings_room_bytes for the preset name and settings,
// each slot's name and source at its longest, and settings for every output
// of its widest filter and every one stored. host_state_size_error()
// refuses a version 7 state by it, so a rename or a trim never makes an
// accepted state impossible to save. An instance that holds a version before
// asks for each version it could save.
std::size_t largest_host_state_size(const HostStateView&) noexcept;
// ROBUST-18: whether `list` is one a saved state can hold, as
// encode_host_state() checks it: 2 to max_list_entries entries with
// increasing positions, a filter each, valid labels and configurations.
// HostFilter::load refuses any other list before reading it. Throws only
// what running out of memory throws: a configuration past the engine's
// limits (std::length_error) is one a state cannot hold either. PERF-84:
// `validated`, for a list whose filters were validated already (one
// decode_host_state() read), checks only the rest.
bool storable_host_list(const HostList&, bool validated = false);
// Throws NewerHostState for state from a newer Convolver, std::length_error
// above the size limit, and std::invalid_argument for anything else malformed.
HostState decode_host_state(std::span<const std::byte>);
// PERF-53: a state of `size` bytes read through `read`, which fills each
// span it is given with the next bytes or throws (a truncated stream), so
// a stream is decoded without first holding all of it. Refuses what the
// other overload refuses; it may stop reading at the first fault.
using HostStateRead = std::function<void(std::span<std::byte>)>;
HostState decode_host_state(std::size_t size, const HostStateRead& read);
// PLUG-58 (jrp's review of 7bd024f, §2.2): what a saved state says before
// its filter, for a reader that needs only that (a VST3 controller restored
// off the UI thread keeps only the settings and bypass). `filter` says
// whether one follows; it is neither read nor checked.
struct HostStateHeader {
    bool bypass = false;
    bool failed = false;
    bool filter = false;
    bool list = false; // EDGE-1: a list follows (version 6), neither read nor checked.
    std::optional<HostSettings> settings = std::nullopt;
    std::string preset_name{};
    // Version 7: the bank and its slots, whose filters follow, and whether
    // output settings do, which are neither read nor checked.
    std::optional<HostBankHead> bank = std::nullopt;
    std::vector<HostSlotHead> slots{};
    bool outputs = false;
    std::optional<bool> never_unfiltered = std::nullopt;
};
// The bytes before the filter, or before version 7's output settings, in any
// state: at most version 8's magic, version, flags, preset name and settings,
// with eight slots whose names are at their longest.
inline constexpr std::size_t host_state_header_bytes = 4240;
// The header of a state of `size` bytes, from `start`, at least its first
// host_state_header_bytes (or the whole state, when shorter). Throws as
// decode_host_state() does for the same parts, and for bytes after the
// header of a state without a filter.
HostStateHeader decode_host_state_header(std::span<const std::byte> start, std::size_t size);
// Host state with a version this build does not read; what() explains.
class NewerHostState : public std::invalid_argument {
  public:
    using std::invalid_argument::invalid_argument;
};

// The sample rate and channel counts a host has negotiated, and the speakers
// its buses carry where the format says: WAV channel-mask bits 0 to 17 (the
// speaker table in plugins/identities.json), one bit per channel in bus order,
// or 0 when the host names no positions a WAV mask can express.
struct HostLayout {
    int sample_rate = 0;
    std::size_t inputs = 0, outputs = 0;
    std::uint32_t input_speakers = 0, output_speakers = 0;
    // VST3-9: the host's rate when it is not a whole number of hertz (a
    // pull-down rate such as 48000/1.001), else 0; sample_rate then holds
    // its whole part. Filters are made for whole hertz, so none suits it.
    double fractional_rate = 0;
    bool operator==(const HostLayout&) const = default;
};

// Sets a layout's rate from a host's rate in hertz (finite and positive):
// whole hertz in sample_rate, or the whole part there and the rate itself in
// fractional_rate. Strict: only a rate within a millionth of a millionth of
// whole hertz, floating-point rounding rather than another rate, counts as
// whole.
void set_host_rate(HostLayout&, double hertz) noexcept;
// The host's rate for messages: "48000 Hz", or "47952.04795 Hz".
std::string host_rate_text(const HostLayout&);
// The same rate: equal whole parts and equal fractional rates.
bool same_rate(const HostLayout&, const HostLayout&) noexcept;
// The same configuration for checking a filter: the same rate and the same
// input and output counts (speakers aside). Adapters count the host's
// configuration as known while it stays the same as one they started with.
bool same_configuration(const HostLayout&, const HostLayout&) noexcept;

// Advisory check of the speakers a filter's outputs are labelled for (its
// channel mask) against the host's output speakers. Empty when they agree, or
// when either side names no speakers: a mask of 0, one that does not give one
// speaker per channel, and one-channel buses are never compared. Channels are
// compared in bus order; in a layout with side (SL SR) and no back (BL BR)
// speakers, SL and SR count as BL and BR (5.1 is written as 0x3F or 0x60F).
// Never a reason to reject a filter: channels are routed by bus index whatever
// the labels say (docs/develop/plugin-identities.md#channel-layouts).
Advice speaker_notice(const Configuration&, const HostLayout&);
// PLUG-69: the notice for a filter that plays on the host. A filter that
// plays as silence (`plays_silence`: every tap zero or below the smallest
// normal float, as the command line warns, ROBUST-11) says so; otherwise
// speaker_notice(). HostFilter finds `plays_silence` once per accepted
// filter (filter_plays_silence()).
Advice filter_notice(const Configuration&, const HostLayout&, bool plays_silence);

// What a HostProcessor plays: a filter, whether it has a dry signal (input c
// to output c, which bypass and Mix's dry share pass) and, for a mono filter,
// the channels it plays on (PLUG-57). Decided once,
// by HostFilter (dry_signal_rule()), and carried with the filter, so that
// processing, bypass, Mix and diagnostics never read it differently from a
// configuration's counts (jrp's review, 7 November 2026).
struct HostPlayback {
    // PLUG-39 step 4a: shared with HostFilter::filter(), never copied; never
    // null (a processor refuses a null one with std::invalid_argument). A
    // processor reads it while it is built and keeps no reference.
    std::shared_ptr<const Configuration> filter;
    bool dry = false;
    // PLUG-10: what Estimated and Clip-safe play for this filter
    // (HostFilter fills them in from the accepted filter's filter_gains()).
    FilterGains gains;
    // EDGE-4: the filter's slot, 0 (A) to 7 (H), which HostProcessor::select()
    // names; each filter of a playback has its own.
    std::size_t slot = 0;
    // PLUG-38, EDGE-4: HostFilter::load() found `filter`, compared in full, to
    // be one it had accepted and held in this slot, perhaps another than
    // `slot`, so an adapter may keep the processor and its history
    // (HostProcessor::keep()) instead of replacing it. Empty everywhere else,
    // and for a session the host is opening (HostRequestKind::session), which
    // keeps nothing from before.
    std::optional<std::size_t> held{};
    // EDGE-3, PLUG-57: 0, or the number of channels a filter with one input
    // and one output plays on, each through the filter (on_each_channel()).
    // `filter` stays the accepted one, shared; a processor lays it out only
    // when it is built or replaced from this, so keep() copies nothing.
    std::size_t each_channel = 0;
    // EDGE-4: a replacement plays without waiting for the music it has not
    // heard (HostProcessor::replace()): for a session the host is opening
    // (HostRequestKind::session), so that nothing of one project is heard in
    // the next.
    bool at_once = false;
    // EDGE-4: the settings that came with the filter, in a project or preset,
    // if any did. The adapter still gives them to the processor as any
    // setting; while the filter waits, the one that plays keeps its own.
    std::optional<HostSettings> settings{};
    // EDGE-4: a host restored the filter, and any settings beside it reach the
    // adapter some other way (LV2's ports, or the defaults for a state from
    // before settings were saved). While the filter waits, what plays then
    // keeps its Mix and never plays at a higher gain.
    bool unknown_settings = false;
    // EDGE-20: no filter plays, but the input itself through an identity one
    // (an empty instance), so HostProcessor::set_never_unfiltered() silences
    // all of it, not only its dry signal.
    bool unfiltered = false;
    // EDGE-4: that as a side of a comparison (No filter), which Gain, Gain
    // mode and Mix leave alone.
    bool plain = false;
    // EDGE-4: whether the louder of this and `partner` is turned down.
    bool match_levels = false;
    // EDGE-4, for a filter compared with another (HostProcessor::replace()).
    // Its loudness, pink_level_db() on the channels it plays on, for
    // set_match_levels(); absent for a silent filter, which is not matched.
    std::optional<double> level_db{};
    // Its own offset, kept from an earlier comparison: part of its gain in
    // every Gain mode, whether levels are matched or not.
    double offset_db = 0;
    // Whole samples added to every output (Match timing).
    std::size_t delay_frames = 0;
    // EDGE-13: FilterDelay::reported() of what plays, both filters of a pair
    // and `delay_frames` included, for HostSettings::report_filter_delay.
    std::size_t own_delay_frames = 0;
    // The filter this one is compared with, which runs beside it to be heard
    // the moment it is chosen; it has no partner of its own. Null for one
    // filter alone.
    std::shared_ptr<const HostPlayback> partner{};
    // EDGE-4: with a partner, the other filters of a bank. Each is prepared to
    // be selected, and hears nothing until then.
    std::vector<HostPlayback> idle{};
    // EDGE-4: one of `idle` that is not prepared, for its size or because it
    // does not suit the host. It takes part in Match levels and cannot be
    // selected.
    bool unprepared = false;
    // EDGE-4: whether the host may select it (HostProcessor::host_select()),
    // and whether that is so only while unfiltered sound may play (No filter).
    bool offered = false, guarded = false;
    // EDGE-4, of the filter to be heard: Never play unfiltered sound is on in
    // what is loaded, so the host may select no `guarded` one once it plays.
    bool never_unfiltered = false;
    // EDGE-4: HostProcessor::requests() when HostFilter::load() began. A slot
    // selected since then stays selected.
    std::optional<std::uint64_t> asked{};
    // EDGE-4: what the user left of a comparison. It plays at `settings`, if any
    // come with it, from its first frame and before the adapter gives them, so
    // its level never jumps; the filter that goes keeps its own.
    bool left_alone = false;
    // EDGE-20: an aligned copy of the filter that plays, whose output settings
    // change with it: it never plays beside the old one or with the old
    // settings (HostProcessor::replace()).
    bool apart = false;
    // Both sides of a blind draw are heard only after the same pause.
    // Reusing a filter's history must not depend on which was drawn.
    bool blind_round = false;
};
// A filter that plays: a dry signal only when the filter itself has as many
// inputs as outputs (PLUG-23), never because the host's counts are equal, and
// feeds every output from the input of its own number (PLUG-130). Reads every
// tap once and may allocate: not for the audio thread.
HostPlayback filter_playback(std::shared_ptr<const Configuration>);
HostPlayback filter_playback(Configuration);
// Whether `c` plays on `host` as it is: its rate, at least its inputs and
// exactly its outputs, or one input and one output on each channel (EDGE-3).
// HostFilter::load() checks the same and gives the reason when it does not.
bool suits_host(const Configuration& c, const HostLayout& host) noexcept;
// EDGE-1: whether some entry of `list` plays on `host`, as a start chooses
// it. May throw std::bad_alloc.
bool suits_host(const HostList& list, const HostLayout& host);
// EDGE-1: a hash of every entry of a list kept whole (its position, kind,
// label and configuration_identity()), so a name saved beside its state
// (VST3's controller state) names the list, whichever entry plays.
std::uint64_t list_identity(const HostList&) noexcept;

// What an instance plays without a usable filter, under the shared adapter
// contract: identity (input c to output c) for an empty instance with equal
// counts; exact silence for unequal counts or when `failed` (a failed initial
// load or a filter that does not suit the host). It carries no answer on the
// dry signal, so give a processor unfiltered_playback().
Configuration unfiltered_configuration(const HostLayout&, bool failed);
// The same, with a dry signal only when `dry` and the host's counts are equal
// (HostFilter passes one for an empty instance, and none after a failed load
// with no filter kept or for a kept filter that does not suit the host).
HostPlayback unfiltered_playback(const HostLayout&, bool failed, bool dry);
// PLUG-23: a filter may have fewer inputs than the host gives the plug-in
// (REAPER gives a VST3 plug-in as many inputs as outputs, so a 2-in, 6-out
// crossover gets 6 of each); it reads the first ones and the rest are
// ignored. The ignored ones in words, "inputs 3–6" or "input 2" with `dash`
// between two numbers; empty when the filter reads every input the host gives.
std::string ignored_inputs(const Configuration&, const HostLayout&, const char* dash = "–");
// EDGE-3 (jrp, 25 November 2026): a filter with one input and one output plays
// on each channel of a host that gives as many outputs as inputs, two or more
// (on_each_channel()), rather than not suiting it. The filter stays as it is
// (it is saved so, and suits a mono track too); what plays is laid out for the
// host at each start.
bool plays_on_each_channel(const Configuration&, const HostLayout&) noexcept;
// EDGE-3: whether a filter routes two inputs to two outputs as true stereo,
// four paths left to left, left to right, right to left and right to right at
// unit gain: how a four-channel IR file used directly plays on two channels,
// and what a .cfg routing them so does.
bool true_stereo_routing(const Configuration&) noexcept;
// EDGE-3: a sentence for the log saying how the filter plays on `host` when
// that is one of those routings ("The filter has one input and one output, so
// it plays on each of the host's 2 channels."), empty otherwise.
std::string routing_sentence(const Configuration&, const HostLayout&);
// PLUG-22: which filter this is, so a name saved beside it (VST3's
// controller state) is shown only while it plays: a 64-bit FNV-1a hash of
// every stored value (rate, counts, mask, delays, and each path's routes,
// gains and samples as their bits), the same on every machine. Two filters
// that differ anywhere differ here, but for a 1 in 2^64 chance. Reads every
// sample, so it runs once, when a filter is accepted (HostFilter).
std::uint64_t configuration_identity(const Configuration&) noexcept;

class HostProcessor;

// What a filter that does not suit the host's configuration means for a load
// (the shared adapter contract, "state that arrives before the host is
// configured"). The adapter decides which applies; HostFilter applies it.
enum class HostLoadCheck {
    // The host's configuration is settled and cannot change (LV2: a layout is
    // its own plug-in): the load is refused, and what was accepted before
    // stays (a failed first load if nothing was).
    refuse_mismatch,
    // PLUG-42 (jrp, 21 November 2026): a file chosen in the window while the
    // host plays audio through the plug-in (VST3, the Audio Unit), which may
    // start it with another configuration later. While an accepted filter
    // suits it and plays, the load is refused, so that one plays on.
    // Otherwise a refusal would protect nothing: the filter is kept, playing
    // silence with the reason, until a start suits it, and is saved as the
    // filter rather than as a failed load. Ardour 8.4 restarts the plug-in
    // with the outputs set in its Pin Connections a little after they are
    // set; a preset loaded in between was refused, never tried at the
    // outputs that suited it, and saved as a failure (HOST-10).
    keep_unless_one_plays,
    // The filter is accepted all the same and kept, playing silence with the
    // reason as failure() until an activation suits it, as an activation keeps
    // one. PLUG-84 (jrp, 6 December 2026): restored state and a session the
    // host opens in VST3 and the Audio Unit, whatever the host's state, as
    // hosts restore before they settle their configuration (REAPER starts
    // the plug-in on stereo buses, restores the project, then gives it the
    // track's channels: jrp's crossover retest, 7 November 2026), and a file
    // chosen while the host is not playing (PLUG-27).
    keep_until_suited,
};

// PLUG-8: why a request to load a filter failed, or why an instance plays
// silence, kept as a value on the control side and never touched by the audio
// thread (docs/develop/plugin-contract.md#failure-reasons). Adapters
// read it from HostFilter::failure(), show it with host_status() and log it
// (docs/develop/plugin-contract.md#status-and-log).
enum class HostFailureKind {
    filter_file,      // The filter file is missing or cannot be read.
    state_unreadable, // The saved state or preset is malformed or the wrong type.
    state_newer,      // The saved state comes from a newer Convolver.
    sample_rate,      // The filter was made for another sample rate.
    channels,         // The filter's channel counts or layout do not suit the plug-in.
    preparation,      // The filter could not be prepared for playing.
    activation,       // The processor could not be built when the host activated.
    saved_failure,    // The restored state records an earlier failed load.
    too_large,        // The filter is too large to save in the plug-in's state (PLUG-12).
    several_filters,  // The folder chosen holds several filters, not one (EDGE-19).
};
// Where a filter came from. Plug-ins cannot tell a preset from a saved
// session: both arrive as state.
enum class HostFilterSource { state, file };
// PLUG-39: what kind of request a load is, which HostFilter::load() uses to
// decide what an accepted one changes (HostChange; the scope table in
// docs/develop/plugin-contract.md#scope-of-each-change).
enum class HostRequestKind {
    // State the host restores, or a preset it chooses: the filter already
    // playing plays on with its history, and the state's settings and bypass
    // apply.
    restore,
    // State the host says comes from a session it is opening (VST3's
    // kProject): as restore, but even the filter already playing is replaced,
    // so the session keeps nothing from the one before.
    session,
    // A filter file or preset chosen in the plug-in: the filter already
    // playing plays on, and the settings apply only when the preset holds
    // them; bypass stays.
    chosen_file,
    // EDGE-4: what the user did to the comparison in Convolver's window
    // (edited_state()): filters this instance holds, or held, in other slots.
    // Bypass stays, and each filter still came from where it came.
    edited,
};
// A transient observation for the editor, never part of saved project state.
// The times are tick counts used only for equality on the same host.
struct HostFileStamp {
    std::uint64_t modified = 0, size = 0;
    bool available = false;
    // PLUG-96: the file's identity (volume and file number), which a
    // replacement changes even at equal size and time. 0 where the system
    // gives none.
    std::uint64_t volume = 0, file = 0;
    std::string target{}; // CFG-5: where a symbolic link leads, even at equal time and size.
    bool operator==(const HostFileStamp&) const = default;
};
// How a window loads a file: one the user chose, one to compare with
// (HostRequest::beside), or the one it chose before, read again by Reload or
// by Auto-Reload (HostRequest::followed). EDGE-19: or the next or previous
// filter in the folder of the one that plays, as if the user chose it.
enum class FileLoad : std::uint8_t { chosen, beside, reload, follow, next, previous };
// EDGE-19: the place a filter reached by stepping through its folder has
// there, among the filters of its kind.
struct HostStep {
    std::size_t position = 0, count = 0; // From 1; 0 for one never stepped from or to.
    std::string folder;                  // Its name, without the folders it is in.
    // The ones passed over on the way, which do not suit the host.
    struct Skipped {
        std::string name, reason;
        bool operator==(const Skipped&) const = default;
    };
    std::vector<Skipped> skipped;
    // Not reached by a step: the filter the user chose, from which a step
    // found no other to go to.
    bool chosen = false;
    bool operator==(const HostStep&) const = default;
};
struct HostRequest {
    HostFilterSource source = HostFilterSource::state;
    std::string path; // The filter file, for HostFilterSource::file.
    // Numbers requests in order, so a later request's outcome is never
    // mistaken for this one's, and the log can name them ("Request 3: ").
    // 0 asks HostFilter to number it. An adapter that numbers requests
    // itself (LV2's generations, counted on the audio thread) numbers all of
    // them, each larger than every earlier one, so the generation and the
    // request number are one counter there.
    // A failure at activation carries the accepted filter's request, which is
    // 0 for an instance that never loaded one.
    //
    // PLUG-85: the other counts that order events each order something this
    // number cannot, and stay:
    // - HostProcessor::publications() orders what was handed to the audio
    //   thread, Latency rebuilds included, and is read there, where the
    //   request number is not: a mute decided from a flag must never
    //   silence a filter published after it (silence(), mute()).
    // - SupersededRequest lets LV2's install callback abandon a request whose
    //   generation a newer one has overtaken while it was prepared, leaving
    //   nothing recorded, which numbering alone cannot undo.
    // - LV2's `dropped` and `refused_here` records keep a generation, so the
    //   control side records the right request's outcome after run() answered
    //   it; `unfiltered` and `refused_mute` are what run() knows of the
    //   playing processor, not an order.
    // - VST3's PairView::generation counts changes to the settings and
    //   bypass that did not come from process(), so the controller takes
    //   them only when they moved; Bridges::stamp() orders what the
    //   processor and the controller did before they paired. Both order
    //   changes between two objects, not requests to one HostFilter.
    std::uint64_t number = 0;
    // EDGE-4: the number under which the file was read, once an edit of a
    // comparison has given what plays a later one; 0 until then.
    std::uint64_t read_as = 0;
    // VST3-11: every file an accepted file's filter was read from (the file
    // itself, then for a .cfg or list the lists and configurations visited
    // and the IRs of each entry kept, but not the IRs of list entries passed
    // over), as read_filter_file() gives them, so a window can reload the
    // filter when one changes (EDGE-1: the whole list, so an edit to an entry
    // that does not play now is kept too). Empty for state and for a refused
    // file.
    std::vector<std::string> files{};
    // PLUG-22: for state, the name saved beside it for the window to show
    // (UTF-8, at most max_filter_name_bytes): the file's name with its
    // extension, never its folder, as the Audio Unit's preset name keeps it.
    // Empty when unknown; a file's request leaves it empty, as the window
    // takes the name from `path`. VST3 keeps the name in the controller
    // state, apart from the component's, and offers it to the filter
    // (HostFilter::offer_name()), which gives accepted() the name of the
    // filter that plays.
    std::string name{};
    // PLUG-53: the preset's own name, which heads the window in place of
    // the filter file's name: HostFilter::load() sets it from the state's
    // HostState::preset_name, so a filter file chosen directly (whose state
    // has none) clears the name of the preset before it. For a .vstpreset
    // chosen in the window, `name` holds the filter file's name it keeps.
    std::string preset{};
    // PLUG-39: what the request is, which decides what an accepted one
    // changes (HostChange).
    HostRequestKind kind = HostRequestKind::restore;
    // PLUG-119: a chosen_file read again by the window's Reload or
    // Auto-Reload, not chosen anew: it never changes Gain mode.
    bool reloaded = false;
    // EDGE-4: a `reloaded` one that Auto-Reload made: the version that plays is
    // kept beside the new one to compare with (HostBankHead::before).
    bool followed = false;
    // In files order, before the first read of each source.
    std::vector<HostFileStamp> stamps{};
    // EDGE-4: when the newest of `files` was changed, in seconds since 1970;
    // 0 when unknown.
    std::int64_t changed = 0;
    // EDGE-4: the user kept this version, and the file holds one changed then,
    // which was set aside. `files` and `stamps` are that one's, so Auto-Reload
    // takes it as seen; Reload compares it with this one.
    std::optional<std::int64_t> newer{};
    // EDGE-4: a chosen_file for the slot compared with, which it fills or
    // takes over; what plays plays on.
    bool beside = false;
    // EDGE-4: for `edited`, the settings before it, which Put Back restores;
    // EDGE-20: for a chosen_file, the settings in use, with which an aligned
    // copy of the filter takes over (alignment.hpp), and whether bypass is on.
    std::optional<HostSettings> before{};
    bool bypassed = false;
    bool aligned = false; // EDGE-20: HostFilter::load() found it to be that copy.
    // EDGE-19: how stepping reached the file, kept as it is read again; and
    // whether the system hides the folder it is in from this program.
    HostStep step{};
    bool folder_hidden = false;
    bool is_folder = false; // EDGE-19: the path is a folder, read as one list.
    void loaded_as(FileLoad how) noexcept {
        followed = how == FileLoad::follow;
        reloaded = followed || how == FileLoad::reload;
        beside = how == FileLoad::beside;
    }
};
inline constexpr std::size_t max_filter_name_bytes = 1024;
// PLUG-53: the filter file's name a request gives its filter, which is saved
// beside its state: a chosen file's own name with its extension, never its
// folder (for a chosen preset, the filter file's name it keeps), or the name
// saved beside state; empty when it has none.
std::string filter_file_name(const HostRequest&);
struct HostFailure {
    HostFailureKind kind = HostFailureKind::state_unreadable;
    HostRequest request;
    // The filter the request carried, when it could be read: rate and counts.
    int sample_rate = 0;
    std::size_t inputs = 0, outputs = 0;
    // True: the instance plays silence. False: a working filter keeps playing.
    bool silent = false;
    // EDGE-1: no entry of a configuration list fits the host; the rate and
    // counts above are those of the entry the message suggests.
    bool list = false;
    // DIAG-41: the host's settings the message names, when it names any:
    // the rate (sample_rate and fractional_rate), the channels (inputs and
    // outputs), or both; a setting it does not name is 0. A report shows
    // the message only while the host still has them.
    std::optional<HostLayout> host;
    // What failed, why and what to change, as the CLI explains its errors.
    // Empty when memory ran out before it could be recorded (ROBUST-7).
    Advice message;
};

// Thrown by a HostFilter::load install callback to abandon a request that a
// newer one has overtaken: load() rethrows it and changes neither the filter
// nor the failure, though the request's number is used up.
class SupersededRequest : public std::exception {
  public:
    const char* what() const noexcept override {
        return "superseded by a newer request";
    }
};

// DIAG-1: problems HostProcessor::process meets while it plays, counted per
// call on the audio thread without locking or allocating, and read on the
// control side (HostProcessor::faults), where adapters explain and log them.
// Each count is the number of process() calls the problem affected.
struct HostFaults {
    // Input samples that were not finite or beyond the float range: played
    // as silence (the call itself succeeds).
    std::uint64_t rejected_input = 0;
    // Output that was not finite or beyond the float range, from extreme but
    // finite input or filter values: those samples are silenced and the
    // filter restarts (reset) after the call, so its tail is lost.
    std::uint64_t output_overflow = 0;
    // The host passed more frames or channels than were set up: the call is
    // refused (false), its output not written. An adapter that refuses a
    // call before process() for not matching the host's setup counts it
    // here too (refuse_call(); VST3, ROBUST-16).
    std::uint64_t invalid_call = 0;
    std::uint64_t total() const noexcept {
        return rejected_input + output_overflow + invalid_call;
    }
    bool any() const noexcept {
        return total() != 0;
    }
    bool operator==(const HostFaults&) const = default;
};
// PLUG-10: what one output actually played, measured by HostProcessor::process()
// on the audio thread from the samples it writes (bypass and Mix included),
// without locking or allocating. Magnitudes are linear: 1 is full scale.
struct HostOutputMeter {
    // The largest magnitude since the meters were last reset (the peak hold).
    float peak = 0;
    // The level now: the largest magnitude, falling by output_meter_fall_db
    // a second as a peak meter's needle falls, so a window that reads twice
    // a second still sees a short burst.
    float level = 0;
    // Samples beyond full scale (magnitude above 1) since the reset.
    std::uint64_t overs = 0;
    bool operator==(const HostOutputMeter&) const = default;
};
inline constexpr double output_meter_fall_db = 20;
// EDGE-20: what one input received since the same reset, before the filter,
// so that a recording that already clips is not blamed on it. The largest
// positive sample of a 16-bit file is input_full_scale, so a recording
// clipped at any depth has samples at it or beyond.
inline constexpr float input_full_scale = 32767.f / 32768;
struct HostInputMeter {
    float peak = 0;         // The largest magnitude.
    std::uint64_t full = 0; // Samples whose magnitude is input_full_scale or more.
    bool operator==(const HostInputMeter&) const = default;
};
// EDGE-23: Convolver's own time per host callback since the meters were
// last reset, measured by the adapter (VST3's process(), the Audio Unit's
// render after it has pulled its input) with the monotonic clock and
// counted by HostProcessor::count_time() on the audio thread. A call that
// is not real time (an offline render) or that has no frames is not
// timed. LV2 does not measure it.
struct HostProcessingTime {
    std::uint64_t calls = 0;       // Host callbacks timed.
    std::uint64_t nanoseconds = 0; // Their time in all.
    std::uint64_t longest = 0;     // The longest one's, in nanoseconds.
    // Calls that took longer than the time of the host's largest block.
    std::uint64_t overruns = 0;
    std::uint64_t frames = 0; // The audio they processed.
    std::size_t block = 0;    // The host's largest block (the time allowed).
    bool offline = false;     // An offline render's call came, and was not timed.
    bool operator==(const HostProcessingTime&) const = default;
};
struct HostMeters {
    std::vector<HostOutputMeter> outputs; // One for each output the processor writes.
    std::vector<HostInputMeter> inputs;   // One for each input the processor reads.
    HostProcessingTime processing;        // EDGE-23.
    // Frames measured since the reset, so a reader can say how long the
    // peak was held and tell that the host has stopped calling process():
    // the count stays the same for a while (view::meter_stop_ms).
    std::uint64_t frames = 0;
    int sample_rate = 0; // The processor's rate.
    // EDGE-4: HostProcessor::waiting_frames(): the filter loaded last is not
    // heard yet, and the one before plays on.
    std::optional<std::size_t> waiting;
    // EDGE-4: during a blind comparison, whose filters the levels would tell
    // apart: `outputs`, `inputs` and `waiting` are empty.
    bool hidden = false;
    // The output with the highest peak (the first of equals; 0 with none),
    // and the samples over full scale on every output.
    std::size_t loudest() const noexcept {
        std::size_t loudest = 0;
        for (std::size_t c = 1; c < outputs.size(); ++c)
            if (outputs[c].peak > outputs[loudest].peak)
                loudest = c;
        return loudest;
    }
    std::uint64_t total_overs() const noexcept {
        std::uint64_t overs = 0;
        for (const auto& o : outputs)
            overs += o.overs;
        return overs;
    }
    bool operator==(const HostMeters&) const = default;
};

enum class HostStatus;
// What HostFilter::observe() found: the faults no earlier call returned.
// `changed`: an accepted load came between the last call and this one, and
// some of `faults` were counted before it, so they belong to the filter it
// replaced and the status does not show them (DIAG-3: they are reported as
// met around a filter change, not divided between the filters).
struct HostFaultReport {
    HostFaults faults;
    bool changed = false;
    // PLUG-86: the status value when they were observed
    // (host_status_value()), from which the rest follows.
    HostStatus status{};
    // The status shows a load failure, or Mismatch, which come before Audio
    // fault (HostFilter::failure_shown()), so it shows none of them.
    bool held() const noexcept;
    // ROBUST-14: held(), and the status shows Mismatch rather than Load
    // failed (HostFilter::waits_for_settings()).
    bool waits() const noexcept;
    bool any() const noexcept {
        return faults.any();
    }
};
// The log text, whose ending never says the status shows Fault for faults
// it does not show.
std::string fault_message(const HostFaultReport&);

// PLUG-39: what an accepted HostFilter::load() requires of the adapter
// besides what plays (HostPlayback, which its install callback receives):
// one value decided inside the load's transaction from the request's kind and
// the state, so that no adapter decides it again. Rows of the scope table
// (docs/develop/plugin-contract.md#scope-of-each-change).
struct HostChange {
    // The settings to apply: the request's own when it holds them, none to
    // leave them as they are. A format whose state always restores its settings
    // fills in its defaults before the load (VST3-4).
    std::optional<HostSettings> settings;
    // The state's bypass, for restored state; none for a chosen file. Only
    // VST3 applies it: the Audio Unit and LV2 leave bypass to the host.
    std::optional<bool> bypass;
};

// EDGE-4: how much later a filter of a bank, `other`, arrives than the bank's
// first, and what was compared, so that nothing is worked out twice.
struct HostLag {
    std::shared_ptr<const Configuration> first{}, other{};
    HostLayout host{};
    std::optional<double> ms{}; // None when they share no route.
};
// EDGE-4: what one side of a comparison plays at under the settings: the sum
// of its gain, its own offset and what Match levels takes off.
struct HostSideLevel {
    std::optional<double> gain_db{}; // applied_gain_db(); 0 for No filter.
    double offset_db = 0, match_db = 0;
    std::optional<double> level_db{}; // Its loudness; none for a silent filter.
    // EDGE-14: what Match loudness adds to Gain for it in Manual, whichever
    // Gain mode plays now; 0 while it is off.
    double loudness_match_db = 0;
    std::optional<double> total_db() const {
        return gain_db ? std::optional(*gain_db + offset_db + match_db) : std::nullopt;
    }
};
// What a bank's filters play at, by their order in HostFilter::levels().
using HostLevels = std::array<HostSideLevel, max_bank_slots>;
// EDGE-4: whether the host may switch a bank (HostFilter::host_switching()):
// the memory its filters prepared would take, which nothing but them and the
// host's channels change, and why not when it may not.
struct HostSwitching {
    std::uint64_t prepared_bytes = 0; // Of every slot together.
    Advice refused{};
    bool on = false;
};
inline constexpr std::uint64_t max_switched_bytes = std::uint64_t(256) << 20;
// EDGE-4: the comparison the user last removed a filter from.
struct HostPutBack {
    std::shared_ptr<const HostBank> bank;
    std::string preset;                              // Its own name.
    HostSettings settings;                           // From before.
    std::array<HostRequest, max_bank_slots> sources; // Of each slot's filter.
    std::uint32_t removed = 0;                       // Its letter.
};

// ROBUST-8: what HostFilter::activation() found for the host, which
// HostFilter::activate() records once the processor built from `playback`
// will play.
struct HostActivation {
    HostPlayback playback;
    // A filter that does not suit the host: why it plays silence.
    std::optional<HostFailure> failure;
    // The filter's notice (filter_notice()), empty if none.
    Advice notice;
    // EDGE-1: for a list kept whole, the entry chosen for the host (an index
    // into HostFilter::list()), and whether it plays as true stereo; none
    // when nothing in the list fits or no list is kept.
    std::optional<std::size_t> entry;
    bool true_stereo = false;
    // EDGE-4: what the start worked out for a bank: for the one that plays, its
    // partner and the others in turn; empty for one filter alone.
    struct Side {
        std::optional<std::size_t> entry; // As `entry` above.
        bool true_stereo = false;
        HostLoudness loudness{};       // Of what plays.
        std::uint32_t timed_entry = 0; // HostSlotHead::entry.
        double delay_ms = 0;
        Advice unsuited{}; // HostFilter::unsuited().
        HostLag lag{};
    };
    std::vector<Side> compared{};
    bool delays_known = false;
};

// PERF-16: how long HostFilter::load() spent in each stage on the thread
// that called it, never on the audio path, so a slow load can be traced to
// its stage. Seconds, from the steady clock. Reading or decoding the filter
// happens before load() and is not here: a caller that times the whole call
// finds it, with the logging after, in the difference.
struct HostLoadTimes {
    // Checking the request (channels, size, the host's rate and channels),
    // finding the filter's identity and keeping it.
    double checks = 0;
    // The peak, tail and gain figures (PLUG-87), or every entry's for a list;
    // near zero when the figure cache already holds them (PERF-47).
    double figures = 0;
    // The install callback: building what plays (the engine's partitions and
    // transforms) and handing it to the audio thread.
    double playback = 0;
    bool installed = false; // The install callback ran.
    double total() const noexcept {
        return checks + figures + playback;
    }
};

// Control side of the shared adapter contract, for every plug-in format
// (docs/develop/plugin-contract.md): which
// filter a load replaces, which filter is saved, and what plays. It does no
// audio work; adapters call it under their control lock.
class HostFilter {
  public:
    // `max_channels` is the format's channel bound, a check on the state itself.
    explicit HostFilter(std::size_t max_channels = max_channel_count)
        : max_channels_(max_channels) {}
    // The accepted filter, which a host saves. Null for an empty instance and
    // after a failed initial load. PLUG-39 step 4a (jrp, 20 November 2026):
    // immutable and shared, by the processor's HostPlayback and by any copy
    // of this HostFilter an adapter keeps for its diagnostics, so a copy is
    // cheap and stays whole however this one changes later.
    const std::shared_ptr<const Configuration>& filter() const noexcept {
        return held_.chosen.filter;
    }
    // EDGE-1 (jrp, 6 December 2026): the configuration list kept whole,
    // which a host saves in place of filter(); null for a single filter or
    // none. filter() is then the entry chosen for the host at the last
    // start, or an accepted load checked against the host: the one that
    // plays, or, while kept_unsuited(), the one the advice suggests.
    const std::shared_ptr<const HostList>& list() const noexcept {
        return held_.list;
    }
    // EDGE-1: the entry of list() that filter() is, or null without a list.
    const HostListEntry* list_entry() const noexcept {
        return held_.list && held_.entry < held_.list->size() ? &(*held_.list)[held_.entry]
                                                              : nullptr;
    }
    // EDGE-1: whether filter() is list_entry() routed as true stereo.
    bool entry_true_stereo() const noexcept {
        return held_.list && held_.true_stereo;
    }
    // EDGE-1: what a name saved beside the state belongs to (offer_name()):
    // list_identity() of list(), or filter_identity() without a list.
    std::uint64_t saved_identity() const noexcept {
        return held_.list ? held_.list_identity : held_.chosen.identity;
    }
    // EDGE-4: the slot filter() is in: its letter, and what the user or a
    // comparison made of it. Slot A, which says nothing, for a filter alone;
    // `source` only for a state that gave it (filter_file_name(accepted())
    // names the file otherwise).
    const HostSlotHead& slot() const noexcept {
        return held_.slot;
    }
    // EDGE-4: the slot of the filter compared with filter(), which this
    // instance holds, plays silently beside it and saves with it; null for
    // one alone.
    const HostSlotHead* partner() const noexcept {
        return partner_ ? &partner_->slot : nullptr;
    }
    // Its filter (of a list, the entry for the host; for No filter, the input
    // unchanged) and that one's filter_identity(); null and 0 without one.
    std::shared_ptr<const Configuration> partner_filter() const noexcept {
        return partner_ ? partner_->chosen.filter : nullptr;
    }
    std::uint64_t partner_identity() const noexcept {
        return partner_ ? partner_->chosen.identity : 0;
    }
    // Why partner() cannot play on the host as last checked, or empty.
    const Advice& partner_unsuited() const noexcept {
        return partner_ ? partner_->unsuited : held_.unsuited; // Only a partner has one.
    }
    // EDGE-4: the other filters of a bank, in letter order: every one that is
    // neither filter() nor partner().
    std::size_t others() const noexcept {
        return others_.size();
    }
    const HostSlotHead& other(std::size_t i) const noexcept {
        return others_[i].slot;
    }
    // The slot with this letter, whichever filter() or partner() it is, or
    // null; and why its filter cannot play on the host as last checked.
    const HostSlotHead* slot(std::uint32_t letter) const noexcept;
    const Advice& unsuited(std::uint32_t letter) const noexcept;
    // EDGE-4: the slot of the one that plays, as the processor knows it
    // (slot_number()) and as Filter Slot shows it: one for both versions of a
    // file.
    std::uint32_t playing_number() const noexcept {
        return slot_number(comparison_, held_.slot.letter);
    }
    std::uint32_t shown_number() const noexcept {
        return comparison_.is_version(held_.slot.letter) ? *comparison_.before : playing_number();
    }
    // EDGE-4: a window shows the one that plays second, right of its partner. A
    // filter keeps its side whichever plays; one that comes in from the rest of
    // a bank has the side of the one it replaces.
    bool plays_second() const noexcept {
        return plays_second_;
    }
    // The filter Filter Slot knows by `number`; null for none.
    const HostSlotHead* numbered_slot(std::uint32_t number) const noexcept;
    // EDGE-4: whether the host's own controls may switch the bank on `host`:
    // every slot is then prepared inside the load. Decided from sizes alone, so
    // a bank qualifies or not the same way on every machine and in every
    // render. Off, with no reason, for one filter alone.
    HostSwitching host_switching(const HostLayout& host) const;
    // EDGE-4, under the adapter's control lock: takes over which filter plays
    // from `processor`, where the host's own controls switch it. Every control
    // call does this first, so that what is saved, shown and edited is what is
    // heard. `asked`: the slot Filter Slot shows, if the host has said, and
    // `chosen` the one it chose where that is another (HostInstance::shown_slot()).
    // With no processor that one is taken here, where the host may choose it. Returns
    // whether another filter plays; if memory runs out nothing changes, and the
    // next call tries again.
    bool follow(const HostProcessor* processor, const std::optional<HostLayout>& host,
                std::optional<std::uint32_t> asked,
                std::optional<std::uint32_t> chosen = std::nullopt) noexcept;
    // EDGE-4: the slot the host's control is at where that cannot play, so what
    // played goes on; none where it can. slot_refusal() says why.
    const std::optional<std::uint32_t>& refused_slot() const noexcept {
        return refused_slot_;
    }
    // Which slot plays, its partner, and what is matched.
    const HostBankHead& comparison() const noexcept {
        return comparison_;
    }
    // Where partner() came from, as accepted() says of filter().
    const HostRequest& partner_accepted() const noexcept {
        return partner_ ? partner_->from : held_.from; // Only a partner's is set.
    }
    // How much later partner() arrives than filter(), in milliseconds, without
    // Match timing; none without a partner, before the host's configuration is
    // known, or when the two share no route or cannot play there.
    std::optional<double> partner_lag_ms() const noexcept;
    // How far apart the first and the last of all the filters arrive, as above.
    double widest_lag_ms() const;
    // What filter(), partner() and the others play at under `settings`, as the
    // processor works it out; empty past the last.
    HostLevels levels(const HostSettings& settings, std::size_t inputs) const noexcept {
        return levels(settings, inputs, comparison_.match_levels);
    }
    // Why No filter cannot be compared with filter(), or where it is one of the
    // two, cannot play; empty when it can.
    Advice no_filter_refusal() const;
    // Whether `slot` is No filter while Never play unfiltered sound is on: it
    // cannot be chosen, in the window or by the host, except that a blind
    // comparison goes on with it, silent.
    bool withheld(const HostSlotHead& slot) const noexcept;
    // What Put Back restores; null when there is nothing. An accepted load
    // of anything else forgets it.
    const HostPutBack* put_back() const noexcept {
        return put_back_ ? &*put_back_ : nullptr;
    }
    // The blind comparison going on, which any accepted load ends but a
    // ComparisonEdit's own; and what Reveal said of the last one, until
    // anything else is accepted but a file read again.
    const std::optional<HostBlind>& blind() const noexcept {
        return blind_;
    }
    const std::optional<HostRevealed>& revealed() const noexcept {
        return revealed_;
    }
    // After an edit was accepted. A round's meters and faults start afresh in
    // `counting`, whether or not another filter plays.
    void set_blind(const HostBlind& blind) noexcept;
    void reveal(HostRevealed) noexcept;
    void count_afresh(HostProcessor* counting) noexcept;
    // Another once filters have come that a window may not have shown yet: any
    // accepted load but the user's own edits and a file read again; and once a
    // blind comparison or a round of it begins or ends.
    std::uint64_t filters_number() const noexcept {
        return filters_number_;
    }
    // What this instance holds as a bank, whether or not saving needs one.
    // Only with a filter. May throw std::bad_alloc.
    std::shared_ptr<const HostBank> bank() const;
    // EDGE-4: whether filter() and partner() are two versions of one file
    // (HostBankHead::before). In a bank the host may choose another slot, and
    // both versions stay held.
    bool versions() const noexcept {
        return partner_ && comparison_.is_version(held_.slot.letter) &&
               comparison_.is_version(partner_->slot.letter);
    }
    // Where filter() is one of two versions, the one read last and the one
    // before it; else what supplied filter().
    const HostRequest& version_now() const noexcept {
        return playing_version(comparison_.now);
    }
    const HostRequest& version_before() const noexcept {
        return playing_version(comparison_.before.value_or(0));
    }
    // What supplied the filter in this slot.
    const HostRequest& source_of(std::uint32_t letter) const noexcept;
    // PERF-26: what a host saves now: filter(), the accepted preset name
    // with it, and failed(), without copying the filter.
    // EDGE-4: of two versions() the one that plays, with what Match levels
    // takes off it under `now` on `inputs` channels, so an adapter whose window
    // follows files gives both; the defaults do for any other.
    HostSnapshot snapshot(const HostSettings& now = {}, std::size_t inputs = 0) const;
    // Static peak bound used for Clip-safe and manual gain advice. Zero without a filter.
    double filter_peak() const noexcept {
        return held_.chosen.peak;
    }
    // PLUG-69: whether every tap of filter() is zero or below the smallest
    // normal float (detail::plays_silence()), found once when it was
    // accepted; false without one. Selects filter_notice()'s warning.
    bool filter_plays_silence() const noexcept {
        return held_.chosen.silent;
    }
    // PLUG-130: whether filter() has a dry signal where it plays: as many
    // inputs as outputs, and every output fed by the input of its own
    // number (own_input_share in attenuation.hpp). Found once when it was accepted; false
    // without one. dry_signal_rule() adds what the host decides.
    bool filter_dry() const noexcept {
        return held_.chosen.dry;
    }
    // The same for some entry of list(), as read or as true stereo.
    bool any_entry_dry() const noexcept {
        return std::ranges::any_of(
            held_.entries, [](const ListFilters& e) { return e.as_read.dry || e.true_stereo.dry; });
    }
    // configuration_tail_frames() of filter(), found when it was accepted; 0
    // without one. The tail an adapter reports while no processor plays; a
    // processor reports its own (HostProcessor::tail_frames()), which also
    // covers a filter it is still fading out (PLUG-39 step 6).
    std::size_t filter_tail() const noexcept {
        return held_.chosen.tail;
    }
    // PLUG-10: filter_gains() of filter(), found when it was accepted; 0 dB
    // for both without one. Accepting the same filter again keeps them
    // (PLUG-39).
    // HostPlayback carries them to the processor.
    const FilterGains& gains() const noexcept {
        return held_.chosen.gains;
    }
    // EDGE-13: the delay of what plays, or why it has none to report: of
    // filter(), found when it was accepted, or of every filter held.
    FilterDelay delay() const;
    // PLUG-22, PLUG-39 step 4: a name kept apart from the filter's state
    // (VST3's controller state), offered with the identity of the filter it
    // names (filter_identity()). A name shows only while its filter plays:
    // accepted() takes it when that filter plays now or when state that
    // names nothing brings it later, in whichever order the host sends the
    // two, and a filter that is refused never renames the one that plays.
    // An accepted file's own name is offered the same way, and state of the
    // filter that plays keeps the name it shows. May throw std::bad_alloc,
    // and then changes nothing.
    void offer_name(std::string name, std::uint64_t identity);
    // PLUG-22: configuration_identity() of filter(), found when it was
    // accepted, so a report never computes it; 0 without one.
    std::uint64_t filter_identity() const noexcept {
        return held_.chosen.identity;
    }
    // True after a failed initial load: nothing accepted, and a load failed.
    bool failed() const noexcept {
        return failed_load_;
    }
    // PLUG-42: an accepted filter plays that suits the host as last checked
    // (no failure found at activation keeps it silent). Only then does
    // HostLoadCheck::keep_unless_one_plays refuse a filter that does not
    // suit; adapters ask it to read a chosen file the same way
    // (read_chosen_file()'s `keep_unsuited`).
    bool plays_suiting() const noexcept {
        return held_.chosen.filter && !start_failure_;
    }
    // The contract's Kept, unsuited state: an accepted filter that does not
    // suit the host's rate or channels, so it plays silence, with no dry
    // share and no bypass (PLUG-84), until a start suits it. After an accepted load(), the filter
    // it kept for that reason (PLUG-42: why depends on the check the adapter passed).
    bool kept_unsuited() const noexcept {
        return start_failure_ && start_failure_->kind != HostFailureKind::activation;
    }
    // PLUG-44 (jrp, 21 November 2026): kept_unsuited() with no newer request
    // refused, so the instance only waits for audio settings that suit its
    // filter. The status shows Mismatch, not Load failed: nothing failed to
    // load, and the filter plays once a start suits it.
    bool waits_for_settings() const noexcept {
        return kept_unsuited() && !load_failure_;
    }
    // DIAG-1: whether host_status() shows a load failure, or Mismatch for a
    // kept filter that does not suit the host, either of which comes before
    // Fault. PLUG-86: read from host_status_value() itself, so it cannot
    // disagree with the status (ROBUST-14: a chosen filter awaiting
    // validation, waiting(), with no newer request refused, whose status can
    // show Fault, does not hold the signal until confirm()). Every call that
    // can change it and is given the processor that plays (load()'s
    // `counting`, start(), fail_request(), confirm(), fail_activation())
    // passes it to HostProcessor::hold_fault_signal(), so the audio thread
    // does not show Fault over it either, and no adapter passes it by hand.
    bool failure_shown() const noexcept;
    // Why the instance plays silence or rejected its last load (PLUG-8).
    // A failure found at activation comes first; it clears at the next
    // activation that suits the filter. A rejected request's failure stays
    // until a later request succeeds, also across activations; that of a file
    // read again outlasts an edit of the comparison while that file is the one
    // the window follows, version_now() (EDGE-4), and that of one refused during
    // a blind comparison outlasts its steps, Reveal included.
    const std::optional<HostFailure>& failure() const noexcept {
        return start_failure_ ? start_failure_ : load_failure_;
    }
    // PLUG-27 (jrp, 20 November 2026): a file chosen while the host was not
    // playing audio through the plug-in (accepted with keep_until_suited)
    // awaits validation until the host plays it, which the adapter reports
    // with confirm(). A start before then may be at a placeholder rate
    // (Audacity 4.0.2 starts its window's copy at 44.1 kHz whatever the
    // project's), too little evidence to tell the user the filter is wrong:
    // while waiting(), the status and the window say the filter is selected
    // and waiting for the host's audio settings (shown_failure()), though it
    // plays silence at that start and the log says so.
    bool awaiting() const noexcept {
        return awaiting_;
    }
    // A start that could not be done at all (fail_activation()) is shown:
    // it is not a check against a rate that may be a placeholder.
    bool waiting() const noexcept {
        return awaiting_ && kept_unsuited();
    }
    // The adapter saw the host playing audio through the plug-in
    // (HostSettling::playing()) on a control call. `playing`, the processor
    // that plays, if any, holds its fault signal to match (failure_shown()):
    // confirming can show a kept filter's Mismatch, which comes before Audio
    // fault (ROBUST-14).
    void confirm(HostProcessor* playing = nullptr) noexcept;
    // failure() as the status and the window show it: without the failure a
    // filter that is waiting() found at a start.
    const std::optional<HostFailure>& shown_failure() const noexcept {
        return waiting() ? load_failure_ : failure();
    }
    // failure()'s message as text, one labelled line per part after the
    // problem (as an exception's what() gives it), for a report or a test;
    // empty if none. The adapters log the parts on one line instead.
    std::string error() const;
    // Why the newest request failed (or the saved failure it restored), even
    // while a failure found at activation comes first in failure(). This is
    // what to log when a load is rejected.
    const std::optional<HostFailure>& rejection() const noexcept {
        return load_failure_;
    }
    // EDGE-19: `asked`, a step, found no other filter: its place says so of the
    // accepted one, unless it went from another file (a refused one).
    void stepped(HostRequest asked) noexcept;
    // The request that supplied the accepted filter (or the saved failure);
    // number 0 before any was accepted.
    const HostRequest& accepted() const noexcept {
        return accepted_;
    }
    // A possible problem that does not stop the accepted filter playing, from
    // the last check against the host (filter_notice()); empty if none. It
    // describes the host as of the last load() with a host or activate(); an
    // adapter that shows it must recheck after the host changes its buses.
    const Advice& notice() const noexcept {
        return notice_;
    }
    // PERF-16: the stages of the last accepted load(); all zero before one.
    const HostLoadTimes& load_times() const noexcept {
        return load_times_;
    }
    // EDGE-20: what this instance does with its outputs. load(), start() and
    // the calls below give it to the processor, so no adapter does, but for a
    // processor it builds itself (give_outputs()).
    const HostOutputs& outputs() const noexcept {
        return outputs_;
    }
    // What accepted loads did to the outputs that the user should know, in
    // sentences: a mute or "Never play unfiltered sound" they lifted, or
    // settings kept for a filter that feeds its outputs differently. Empty
    // for nothing. It stays until it is read, a load undoes what it says or
    // the host opens a project.
    const std::string& outputs_note() const noexcept {
        return outputs_note_.text;
    }
    // The same of the last accepted load alone, for the log.
    const std::string& outputs_load_note() const noexcept {
        return outputs_note_.last;
    }
    // The user has seen outputs_note(): it is empty from now on.
    void outputs_note_read() noexcept;
    // The user's change, for every output at once (none past the end: those
    // become neutral). Returns why it is refused, changing nothing: a value
    // out of range, or a project that could no longer be saved. `playing`,
    // the processor that plays, if any, plays it from its next call. May
    // throw std::bad_alloc, changing nothing.
    Advice set_outputs(std::vector<HostOutputSettings>, HostProcessor* playing);
    // The outputs to solo, from 0; none ends the solo. Any number past the
    // filter's outputs silences all the others too.
    void set_soloed(std::vector<std::size_t>, HostProcessor* playing);
    // "Never play unfiltered sound". Returns why it is refused, as
    // set_outputs().
    Advice set_never_unfiltered(bool, HostProcessor* playing);
    // Gives `processor` the settings, for one built outside start(), before
    // it plays. Allocates nothing.
    void give_outputs(HostProcessor& processor) const noexcept;
    // Load decoded state: a filter, none to return to an empty instance, or a
    // saved failed load (plays silence). Returns what else the accepted
    // request requires (HostChange: the settings and bypass to apply),
    // decided from `request.kind` and the
    // state; the install callback receives what to play, which for a
    // request holding the filter already playing says so
    // (HostPlayback::playing), and passes it to HostProcessor::play(). Checks on the state itself
    // always run, including that it fits the saved-state limit (PLUG-12), so whatever is accepted
    // can be saved. Checks against the host run when `host` is given (its configuration is known);
    // `install` then receives what to play and may throw to reject, or throw SupersededRequest to
    // abandon the request with nothing recorded or changed (a newer request has arrived). Without
    // `host`, well-formed state is accepted and checked at activation. On rejection this records
    // the error, keeps the accepted filter (a failed initial load if there was none) and throws
    // std::invalid_argument with an explanation or propagates std::bad_alloc on allocation
    // failure. failed() is set before allocating for the record (ROBUST-7). A transaction:
    // everything kept is built before `install` is called and nothing after it throws, so `install`
    // must publish as its last step (prepare, which may throw, then publish, which cannot). What
    // plays is then always what is saved, even when memory runs out. `request` says where the state
    // came from (numbered if 0). `counting`: the processor that plays (if any). An accepted load
    // clears its fault baseline (HostProcessor::clear_faults()) and observes from the same
    // snapshot, so faults shown afterwards are only the new filter's, and resets its meters
    // (HostProcessor::reset_meters(), PLUG-10). `check` says what a filter
    // that does not suit `host` means (HostLoadCheck).
    HostChange load(HostState, const std::optional<HostLayout>& host,
                    const std::function<void(const HostPlayback&)>& install = {},
                    HostRequest request = {}, HostProcessor* counting = nullptr,
                    HostLoadCheck check = HostLoadCheck::refuse_mismatch);
    // A load that failed before decoding (malformed state, unreadable file):
    // recorded as load() records a rejection. Does not throw: if memory runs
    // out, the record keeps the kind and the request's number and source
    // without its path (ROBUST-7).
    // `carried`, when given, is the filter the request held (a readable file
    // made for another rate or other channels): the failure keeps its rate
    // and counts for the short status text. Its paths are not used.
    // `host`, when given, is the host's settings `why` describes (DIAG-41):
    // those a file was refused for, its rate or channels
    // (FilterFileFailure::host).
    void reject(HostFailureKind, Advice why, HostRequest request = {},
                const Configuration* carried = nullptr,
                const std::optional<HostLayout>& host = std::nullopt) noexcept;
    // ROBUST-7: a request failed, recorded or not. Without an accepted filter
    // the instance now fails (failed()): it plays silence, and saved state
    // records the failure. Allocates nothing, so it cannot fail. reject() and
    // a refused load() do this before they record anything. Adapters call it
    // with `playing`, the processor that plays (if any), after every request
    // that failed, also one that failed before its failure could be recorded
    // (memory ran out building the message): an instance with no accepted
    // filter then silences `playing` (HostProcessor::silence()), so a failed
    // first load plays silence rather than the unfiltered input. failure()
    // may then be missing, or describe an earlier request. PLUG-86: it also
    // holds `playing`'s fault signal to match the refusal (failure_shown()),
    // with an accepted filter too.
    void fail_request(HostProcessor* playing = nullptr) noexcept;
    // What to play under `host` at activation: the accepted filter when it
    // suits the host. Otherwise silence and an error, keeping the filter, so
    // correcting the host's rate or layout brings it back. It may throw
    // (memory for the reason) and changes nothing. start() builds the
    // processor from `playback` and calls activate() only once nothing can
    // stop that processor from playing, so one that cannot be built leaves
    // the failure, the notice and the fault count as they were (ROBUST-8).
    HostActivation activation(const HostLayout& host) const;
    // Records an activation whose processor will play: its failure and
    // notice, and the fault count starts again for the new processor, which
    // counts from 0. Takes `failure` and `notice`, leaving `playback`. The
    // activation must be this filter's own activation(), with nothing changed
    // since (start() does this): its failure, set only for a filter, becomes
    // how the start left the state (kept_unsuited()); one given without a
    // filter is dropped.
    // Allocates nothing, so it cannot fail.
    void activate(HostActivation&&) noexcept;
    // PERF-72: after a load whose playback went to a new processor built for
    // its Latency (HostInstance::install()) rather than to the one playing.
    // load() has recorded what activate() would for the same host, the
    // failure and the notice, so only the fault count starts again, for the
    // new processor, which counts from 0. Allocates nothing.
    void restarted() noexcept;
    // EDGE-1: before a start, makes filter() the entry of list() that a start
    // under `host` plays, with its figures, before start(), which chooses the
    // same entry. Changes nothing without a list or when no entry fits. May
    // throw std::bad_alloc, changing nothing.
    void choose_entry(const HostLayout& host);
    // PLUG-61: every adapter's processor start, for a host start or a new
    // Latency. Builds the processor for what activation(host) finds, sets
    // its bypass and resets it (fully bypassed or fully wet, without a ramp),
    // then records the activation (activate()) and holds the processor's
    // fault signal while a failure is shown (failure_shown()). The adapter
    // hands it to the audio thread, which must not fail (ROBUST-8). Throws,
    // changing nothing, when the processor cannot be built.
    std::unique_ptr<HostProcessor> start(const HostLayout& host, std::size_t max_frames,
                                         const HostSettings& settings, bool bypassed);
    // The adapter could not build a processor for what activation() returned
    // when the host started it, so it plays silence; recorded until the next
    // activate(). The fault count starts again, as for a new processor.
    // ROBUST-9: record silence and the request even if the explanation
    // runs out of memory. Hold any earlier processor's fault signal to match.
    // The exception's problem goes in the headline, with its cause, fix
    // and note in their own fields. Null means no reason was available.
    void fail_activation(const std::exception* error, HostProcessor* playing = nullptr) noexcept;
    // DIAG-1: processing faults since the filter that plays was accepted or
    // the instance last started (activate()), whichever is later. host_status()
    // shows them as HostStatus::fault after any load failure.
    const HostFaults& faults() const noexcept {
        return faults_;
    }
    // Takes the processor's counts (HostProcessor::faults(), totals since it
    // was built), updates faults() from them and returns the faults that no
    // earlier call returned, for the adapter to log. activate() starts the
    // count again for a new processor, so call this before discarding the old
    // one. An accepted load clears faults(); the faults it leaves unreturned
    // are returned by the next call with `changed` set.
    HostFaultReport observe(const HostFaults& totals) noexcept;
    // PERF-64: raised by every call that may change what the getters give,
    // so an unchanged revision means an unchanged report (host_report(),
    // HostReportCount). A call an open window makes at every read, such as
    // confirm(), raises it only when something changed. Never 0. A new
    // filter starts at 1; every later value is new to the process, so one
    // filter never shows the same revision for two states. A copy keeps its
    // original's until either changes (a moved-from filter is not read).
    std::uint64_t revision() const noexcept {
        return revision_;
    }

  private:
    void touch() noexcept;
    // EDGE-4: follow()'s steps.
    bool follow_slots(std::size_t plays, std::optional<std::size_t> beside,
                      const std::optional<HostLayout>& host) noexcept;
    // EDGE-20: makes `next` outputs(), for the processor that plays too, if
    // the instance could still be saved; otherwise says why not.
    Advice take_outputs(HostOutputs next, HostProcessor* playing);
    void commit_outputs(HostOutputs next, HostProcessor* playing) noexcept;
    HostRequest numbered(HostRequest);
    // `list`: the failure is that no entry of a list kept whole fits
    // (HostFailure::list).
    // `host`: the settings the request was checked against (HostFailure::host).
    [[noreturn]] void refuse(HostFailureKind, Advice why, const HostRequest&, const Configuration*,
                             const std::optional<HostLayout>& host, bool list = false);
    void record(HostFailureKind, Advice why, const HostRequest&, const Configuration*,
                const std::optional<HostLayout>& host);
    // ROBUST-9: fail_activation()'s record, without allocating, then its
    // message and full request, which may throw (the record stands).
    void fail_activation_unexplained() noexcept;
    HostFailure& record_unexplained(HostFailureKind, const HostRequest&, const Configuration*,
                                    const std::optional<HostLayout>& host) noexcept;
    // PLUG-63: the accepted filter with the figures found for it when it
    // was accepted, replaced whole by an accepted load's commit. A new
    // figure is a member here, found in find_figures(), with its accessor.
    struct AcceptedFilter {
        std::shared_ptr<const Configuration> filter; // filter()
        double peak = 0;                             // filter_peak()
        std::size_t tail = 0;                        // filter_tail()
        std::uint64_t bytes = 0; // EDGE-4: what it takes prepared, for host_switching().
        FilterGains gains;       // gains()
        std::optional<double> file_level_db; // EDGE-14: FilterGains::level_db.
        FilterDelay delay;                   // EDGE-13
        std::uint64_t identity = 0;          // filter_identity()
        // PERF-47: the figure cache's keyed hash of `filter`, beside identity.
        std::uint64_t keyed = 0;
        bool silent = false; // filter_plays_silence()
        bool dry = false;    // filter_dry()
        // Every figure of `filter` (control thread; may throw
        // std::bad_alloc). Taken from the process's figure cache when this
        // filter has been accepted before, by any instance. PERF-61: `nonfinite_path` is the first
        // path of `filter` holding a nonfinite tap, or its path count for none, as
        // detail::filter_key() found it; validating `filter` then reads no taps again.
        void find_figures(std::size_t nonfinite_path);
        // What plays on `host`: the filter itself, shared, with its figures.
        HostPlayback playback(const HostLayout& host) const;
    };
    std::size_t max_channels_;
    // EDGE-1: for each entry of a list kept whole, the filter as read and, for
    // a four-channel IR file that is not B-format, as true stereo (else
    // empty), each with its figures, found when the list was accepted, so a
    // start only chooses.
    struct ListFilters {
        AcceptedFilter as_read, true_stereo;
        // The one a start plays, as true stereo or as read.
        const AcceptedFilter& played(bool stereo) const noexcept {
            return stereo ? true_stereo : as_read;
        }
    };
    // EDGE-4: a filter this instance holds, in a slot of its own: the one that
    // plays, its partner() or another of the bank.
    struct HeldFilter {
        // The filter or, of a list kept whole, the entry chosen last.
        AcceptedFilter chosen;
        std::shared_ptr<const HostList> list; // list().
        std::vector<ListFilters> entries;
        std::size_t entry = 0;
        bool true_stereo = false;
        std::uint64_t list_identity = 0;
        HostSlotHead slot;
        // Of the filter, or of each entry; empty without a filter.
        std::vector<HostLoudness> loudness;
        Advice unsuited;  // unsuited(), but for the one that plays.
        HostRequest from; // partner_accepted(), likewise.
        HostLag lag{};    // Behind the bank's first filter.
        void take(std::size_t entry_, bool true_stereo_) noexcept;
        void forget_saved_loudness() noexcept; // Those of a list's other entries.
        // No filter: `chosen` is the input unchanged, for the host's channels.
        bool none() const noexcept {
            return slot.kind == HostSlotHead::Kind::no_filter;
        }
    };
    const HostRequest& playing_version(std::uint32_t letter) const noexcept {
        return comparison_.is_version(held_.slot.letter) ? source_of(letter) : accepted_;
    }
    HeldFilter held_;
    std::optional<HeldFilter> partner_;
    std::vector<HeldFilter> others_; // In letter order; only with a partner.
    HostBankHead comparison_;
    bool second_side(std::uint32_t was, std::uint32_t beside, std::uint32_t now,
                     std::uint32_t other) const noexcept;
    bool second_after(std::uint32_t now, std::uint32_t other, const HostBankHead& head,
                      bool goes_on) const noexcept;
    bool plays_second_ = false; // Only with a partner.
    // While two versions are held: Match levels was off at some moment.
    bool unmatched_ = false;
    std::optional<HostBlind> blind_;
    std::optional<HostRevealed> revealed_;
    std::optional<std::uint64_t> asked_; // HostPlayback::asked, as follow() last saw it.
    std::optional<std::uint32_t> refused_slot_;
    std::optional<HostPutBack> put_back_;
    std::uint64_t filters_number_ = 0;
    HostRequest accepted_; // The request that supplied held_.chosen.filter (or the saved failure).
    // offer_name(): the name offered last, and the identity of its filter.
    struct OfferedName {
        std::string name;
        std::uint64_t identity = 0;
    };
    std::optional<OfferedName> offered_name_;
    std::uint64_t requests_ = 0;
    // PLUG-72, PLUG-103: the instance's state, which every predicate above
    // reads, kept once each. What it holds: an accepted filter
    // (held_.chosen.filter set), a failed first load (failed_load_, set only
    // without a filter) or nothing. How the last start, or an accepted load
    // checked against the host, left it: start_failure_ (below) is present
    // exactly while that left it silent for a reason of its own (a Failed
    // or Empty instance's silence is not one), and its kind tells a filter kept that
    // does not suit the host (kept_unsuited(): sample_rate or channels, only
    // ever recorded for a filter) from a start whose processor could not be
    // built (fail_activation(): activation). awaiting_: a chosen filter
    // awaits validation (awaiting(), PLUG-27), set only with a filter.
    // failed_load_ is a flag of its own, not read from load_failure_,
    // because a request that fails before its failure can be recorded
    // (memory ran out: fail_request()) still leaves the instance failed.
    bool failed_load_ = false;
    bool awaiting_ = false;
    // The figures for `filter`: those of a filter this instance holds
    // already when equal in full, else found (find_figures()).
    AcceptedFilter figures_for(std::shared_ptr<const Configuration> filter) const;
    // A filter or a list with every figure a start needs, `entry` of the list
    // chosen; its loudness is not measured yet.
    HeldFilter hold(std::shared_ptr<const Configuration> filter,
                    std::shared_ptr<const HostList> list, std::size_t entry,
                    bool true_stereo) const;
    // EDGE-4: a filter chosen from a file as the bank it is saved in, when it
    // joins a comparison or keeps what its slot says; null when neither. A
    // preset may hold a bank of one, which it takes from the state.
    std::shared_ptr<const HostBank> in_its_slot(HostState&, HostRequest&) const;
    // EDGE-4: whether a file read again is kept beside the version before it,
    // or takes the place of the newer of two versions; false for one that
    // replaces what plays as any chosen file does.
    bool keeps_versions(const HostState&, const HostRequest&) const;
    // The slots with the one of two versions that `state`, restored by the
    // host, holds chosen to play as it was saved; null when it holds neither.
    std::shared_ptr<const HostBank> restored_version(const HostState&,
                                                     const std::optional<HostLayout>&) const;
    // The bank with one of the two versions in the slot both stand for, as loud
    // as all of it is now, which is what a project holds.
    HostBank saved_with(bool before, const HostSettings&, std::size_t inputs) const;
    HostLevels levels(const HostSettings&, std::size_t inputs, bool matched) const noexcept;
    // host_state_size_error() of `state`, or for two versions of a file with
    // each of them, as only one is ever saved.
    static Advice size_error(const HostState& state);
    // Whether what is held needs a bank to be saved.
    bool in_a_bank() const noexcept;
    // Chooses what `other` plays on `host`, or says why nothing, and of which
    // kind that is. `beside_dry`: every filter beside it has a dry signal.
    static HostFailureKind fit_other(HeldFilter& other, bool beside_dry, const HostLayout& host,
                                     const char* name);
    // Says which filters of a playback() this instance holds already
    // (HostPlayback::held). `all`: they, in its order.
    void mark_held(HostPlayback&, std::span<const HeldFilter* const> all, const HostLayout&) const;
    // Measures what comparing filters needs and no state gave: the loudness of
    // each, the lags of the first two and, for Match timing, every lag and
    // delay. `one_suits`: the first suits the host; the others say themselves,
    // and one that does not is neither measured nor delayed.
    static void compare(std::span<HeldFilter* const> all, HostBankHead&, const HostLayout&,
                        bool one_suits);
    static bool measurable(const HeldFilter&, std::span<const HeldFilter* const> all,
                           bool one_suits) noexcept;
    // HeldFilter::lag of `which` of a bank's filters, where not known already.
    static void measure_lags(std::span<HeldFilter* const> which, std::span<HeldFilter* const> all,
                             const HostLayout&, bool one_suits);
    // The loudness of a held filter on `inputs` channels, or none.
    static std::optional<double> level_db(const HeldFilter&, std::size_t inputs) noexcept;
    // EDGE-13: what those held (all_of()) that suit the host have to report
    // together, also while the first does not: the host may switch to another.
    static FilterDelay delay_of(std::span<const HeldFilter* const> all, const HostBankHead&,
                                bool one_suits) noexcept;
    // host_switching() for these.
    static HostSwitching switching(std::span<const HeldFilter* const> all, bool one_suits,
                                   const HostLayout&);
    // Every filter held: the one that plays, its partner, then the others.
    template <class Self> static auto all_of(Self& self);
    // What a held filter plays: silence, at the filter's gain, unless it
    // `suits` the host.
    static HostPlayback side(const HeldFilter&, const HostBankHead&, const HostLayout&, bool suits);
    // The whole bank, the one that plays first, or that alone.
    static HostPlayback playback(std::span<const HeldFilter* const> all, bool one_suits,
                                 const HostBankHead&, const HostLayout&);
    // The fault records: why the newest request was refused (or the saved
    // failure it restored), and why the last start does not play, which is
    // also how it left the state (above). Set by load()'s commit, activate()
    // (activation() finds a failure only for a filter) and
    // fail_activation().
    std::optional<HostFailure> load_failure_, start_failure_;
    Advice notice_;
    HostOutputs outputs_; // EDGE-20: outputs().
    HostOutputsNote outputs_note_;
    HostLoadTimes load_times_; // PERF-16: load_times().
    // faults(); the processor's totals at the last clear (the audio side's
    // baseline too) and at the last observe().
    HostFaults faults_, cleared_, observed_;
    bool changed_ = false;       // HostFaultReport::changed for the next observe().
    std::uint64_t revision_ = 1; // revision(); touch() gives every later one.
};

// DIAG-1: what a host's status display shows for an instance, for formats
// with no editor (a read-only parameter in VST3 and AU). The status follows
// failure(): a refused replacement shows "load failed" although the previous
// filter keeps playing, as LV2's status port does.
enum class HostStatus {
    // A filter is accepted and suits the host (PLUG-22: "Active", not
    // "Playing": the plug-in cannot tell whether the host's transport runs).
    active = 0,
    no_filter = 1, // An empty instance: identity, or silence for unequal counts.
    // The newest request failed, a saved failure was restored, or the
    // accepted filter could not start, so a refusal or silence needs the
    // user's attention.
    load_failed = 2,
    // "Waiting for host": a filter is accepted but the host has sent no
    // audio settings yet, so it cannot be checked.
    unchecked = 3,
    fault = 4, // HostFilter::faults(): the audio met a problem while playing.
    // PLUG-22: the host or the window bypasses an instance with a filter, and
    // nothing is wrong: the input plays unfiltered, or silence for unequal
    // counts. Without a filter the status stays No filter.
    bypassed = 5,
    // DIAG-28 (jrp, 4 December 2026): "Mismatch": a filter is kept
    // although the host's audio settings do not suit it (PLUG-44,
    // HostFilter::waits_for_settings()), so it does not play until they do:
    // silence, with no dry share and no bypass (PLUG-84, jrp, 6 December
    // 2026). Before DIAG-28 it shared Waiting's value; it is added last so
    // that the others keep their numbers.
    mismatch = 6,
    // DIAG-40 (jrp, 13 December 2026): "Silent": the filter suits the host
    // and is not bypassed, but its outputs are silent: every tap is zero or
    // too small to play (HostFilter::filter_plays_silence()), or the Gain
    // mode has no gain for it (applied_gain_db()), and Mix lets no dry
    // signal through. Where the dry signal still plays the status stays
    // Active, as Status never names silence that is not happening (4
    // December 2026). Added last, so the others keep their numbers.
    silent = 7,
};
struct HostStatusLine {
    HostStatus status = HostStatus::no_filter;
    // One line of at most max_status_text characters (ASCII), saying what the
    // instance plays and, after a failure, why, in short; the full
    // explanation is HostFilter::failure()'s message, which adapters log.
    std::string text;
    bool operator==(const HostStatusLine&) const = default;
};
inline constexpr std::size_t max_status_text = 127; // VST3's String128, less its terminator.
// `host` is the configuration the instance plays under, or nullopt while it
// is not known (VST3 before activation, AU before initialization).
// `log_written` false (host_log_written()) says the Convolver log could not
// be written, instead of pointing to it. `settings` are the instance's Gain
// and Mix (PLUG-10): without a filter the text says how they change the
// input that passes. `bypassed`: the instance is bypassed; a load failure or
// a fault still comes first, as both need attention.
// `chooses_files`: the plug-in has a window that chooses filter files, so
// with no filter the text names choosing one before a preset (PLUG-33).
// `latency_in_use`: the latency the processor plays at, where the adapter
// knows it; when it differs from settings.latency, the Latency chosen is not
// in use yet, and the line says so (DIAG-10). The line also says when the
// filter has no gain figure for the Gain mode and plays silence.
// The status alone, in the order host_status() gives it (PLUG-39 step 4): a
// load failure (Mismatch instead for a filter that waits for settings that
// suit it, HostFilter::waits_for_settings()), then a fault (unless a failed
// load left no filter), then Bypassed with a filter, then the filter (Active
// once the host's configuration is known, Waiting for host before), then a failed
// load, then No filter. `host_known`: the instance plays under a known configuration.
// Silent (DIAG-40) needs the settings: only the overload below gives it.
// Adapters with a status of their own (LV2's port) map this value rather
// than ordering the record again.
HostStatus host_status_value(const HostFilter&, bool host_known, bool bypassed = false) noexcept;
// DIAG-40: the same, then Silent for Active when the outputs are silent
// under `host` with `settings` (HostStatus::silent), as host_status() and
// the window give it. Adapters that publish the Status value use this one;
// it depends on Mix and the Gain mode as well as on the record.
HostStatus host_status_value(const HostFilter&, const std::optional<HostLayout>& host,
                             const HostSettings& settings, bool bypassed) noexcept;
HostStatusLine host_status(const HostFilter&, const std::optional<HostLayout>& host,
                           bool log_written = true, const HostSettings& settings = {},
                           bool bypassed = false, bool chooses_files = false,
                           std::optional<std::size_t> latency_in_use = std::nullopt);
// Whether a dry signal exists under `host` (Mix's dry share and bypass pass
// input c to output c), and if not, why.
enum class HostDrySignal {
    present,
    // The filter's inputs and outputs differ: the one playing (PLUG-23: its
    // own counts, not the host's), or one kept that could not be started.
    filter_counts,
    // PLUG-130 (jrp, 26 December 2026): the counts are equal, but some
    // output is not fed by the input of its own number, as in a
    // stereo two-way crossover with 4 inputs and 4 outputs, so passing the
    // input could send full-range sound to a tweeter.
    filter_routes,
    // A load failed and no filter is kept (HostFilter::failed()): Convolver
    // cannot tell that the failed filter was not a crossover (jrp, 7
    // November 2026).
    failed_load,
    // No filter plays and the host's inputs and outputs differ.
    host_counts,
    // PLUG-84 (jrp, 6 December 2026): the filter kept does not suit the
    // host (HostFilter::kept_unsuited()), so the instance plays silence, as
    // after a failed load: Convolver does not check whether a kept filter
    // or list is a crossover, and a mismatch is never mistaken for playing.
    mismatch,
    // EDGE-20 (jrp, 26 December 2026): there would be one, but "Never play
    // unfiltered sound" is on (HostOutputs::never_unfiltered).
    chosen,
};
// A dry signal exists only when what plays has as many inputs as outputs:
// the filter when one plays, which must also feed every output from the input
// of its own number (PLUG-130); with none playing, the host, and a filter kept
// that could not be started too. A crossover that feeds every output from its
// own input as well, such as one that sums both inputs into every output, or
// one tweeter's filter with one input and one output, cannot be told from
// room correction by its routes, so it has one. None for a kept filter that does not suit
// the host (PLUG-84), and none after a failed load with no filter kept, with
// one output too (jrp, 7 November 2026). None while "Never play unfiltered
// sound" is on, with no filter too (EDGE-20). Allocates nothing.
// Before the host is known (`host` empty), only what holds whatever the
// host: failed_load when nothing can give a dry signal (no filter kept after
// a failure), otherwise the filter's own counts and routes (present with no
// filter; for a list, whose entry is not chosen yet, present unless no entry
// can give one). Status, the report and the log all use it.
HostDrySignal dry_signal_rule(const HostFilter&, const std::optional<HostLayout>& host) noexcept;
inline bool dry_signal(const HostFilter& filter, const HostLayout& host) noexcept {
    return dry_signal_rule(filter, host) == HostDrySignal::present;
}
// Why there is no dry signal, in words completing "..., so there is no dry
// signal" ("the filter's inputs and outputs differ"); empty when there is one.
const char* no_dry_reason(HostDrySignal) noexcept;

// PERF-72: tests count the filters HostProcessor prepares (each engine it
// builds, for a new processor or a replacement) by setting this; called on
// the thread that prepares, never on the audio thread.
inline void (*preparing_filter_for_tests)() = nullptr;

// Prepared planar host boundary. Float DSP with float/double host buffers.
// Input and output channel counts follow the configuration and may differ.
// PLUG-23: the processor may take more inputs than the configuration has
// (`inputs`, the host's input count); the filter reads the first ones and the
// others are ignored. Each filter keeps its own rule for the dry signal
// (Mix's dry share and bypass), which its HostPlayback carries: input c to
// output c only when the filter itself has as many inputs as outputs and
// feeds each output from its own input, never because the host's counts are
// equal, so a 2-in, 6-out crossover on 6 inputs never sends unfiltered audio
// to an output.
//
// Control: construction, replace, prepare, publish, silence, collect,
// destruction; serialize these calls. Audio: process, set_bypass, reset, mute,
// publications; one audio thread per instance. Control and audio may overlap
// only for replace, prepare, publish, silence and collect. Teardown requires
// stopped audio.
class HostProcessor {
  public:
    // What `playback` says to play, with the dry signal it carries
    // (HostFilter's decision, or filter_playback()'s); never decided from the
    // channel counts here. A mono filter is laid out on each channel when
    // the playback's each_channel is set (PLUG-57). PLUG-10: the settings
    // apply from the first frame: gain and mix, and the latency as the block
    // size; throws std::invalid_argument if the latency is not one of
    // host_latencies.
    // PLUG-23: takes `inputs` input channels (at least the filter's; 0 means
    // the filter's). Replacements may have any input count from 1 to
    // `inputs`, and the same rate and outputs.
    HostProcessor(const HostPlayback& playback, std::size_t max_frames, const HostSettings& = {},
                  std::size_t inputs = 0);
    // A latency of any number of frames, not only one the plug-ins offer, for
    // tests and measurements: HostProcessor(playback, 64, 8). A class rather
    // than a bare count, so that HostProcessor(playback, 64, {}) means the
    // default settings, not a latency of 0 (found by PLUG-60's review).
    struct AnyLatency {
        AnyLatency(std::size_t count) noexcept : frames(count) {} // Implicit by design.
        std::size_t frames;
    };
    // The default settings at that latency.
    HostProcessor(const HostPlayback& playback, std::size_t max_frames, AnyLatency block);
    ~HostProcessor();
    // Control thread: change the callback limit between blocks. The internal
    // chunk size, filter, history and ramps stay as they were. Invalid limits
    // leave the old limit in force. max_frames() is safe on the audio thread.
    bool set_max_frames(std::size_t frames) noexcept;
    // The most samples one call may carry on the processor's wider side
    // (inputs or outputs): channels times frames. set_max_frames() refuses
    // a limit past it.
    static constexpr std::size_t max_block_samples = std::size_t(1) << 24;
    std::size_t max_frames() const noexcept;
    HostProcessor(const HostProcessor&) = delete;
    HostProcessor& operator=(const HostProcessor&) = delete;
    // Prepare off-thread; latest pending state wins. A filter that is published
    // before any frame has been processed since construction or reset is
    // installed directly. Otherwise (EDGE-4; jrp, 26 December 2026) it hears
    // the input silently for the Latency and then its declared tail, at most
    // 3 seconds of it, while the filter before plays on, and crossfades over
    // 5.33 ms (256 frames at 48 kHz): fading in sooner leaves a hole in the
    // sound. Silence just before counts as heard, and only the Latency
    // remains when nothing plays (mute(), or no gain in this mode) or for
    // HostPlayback::at_once. EDGE-20: with HostPlayback::apart the one before
    // fades out alone, no output plays until its delay holds nothing of it and
    // the settings given with the new one are in place, and only then does that
    // one ramp up, over 1.33 ms. One published meanwhile takes its place, waits
    // in turn, and the one it replaced is never heard; one published during
    // the crossfade follows it. Settings that came with the waiting filter
    // (HostPlayback::settings) leave the one that plays as it was; a change
    // made meanwhile applies to both, but a new Gain mode never makes the one
    // that plays louder. reset() ends a transition in progress (the
    // newer filter plays at once), so a filter published before audio resumes
    // is installed directly.
    //
    // EDGE-4: a processor can hold a bank of up to eight filters, in slots 0 to
    // 7, to compare them. The one that plays and the one it is compared with
    // hear everything all the time, at twice the work; the others are
    // prepared and idle. replace() fills or replaces a slot; the slot that
    // plays is replaced as above, and another without a change to what plays.
    // It is heard once it has heard its whole declared tail, however long, so
    // that the comparison is fair.
    //
    // Without a slot, a playback is all there is to play: the filter to be
    // heard, with its partner and the rest of its bank. A filter it says is held
    // already (HostPlayback::held) keeps its engine where the others allow it,
    // and a slot it does not name is emptied.
    void replace(const HostPlayback&);
    void replace(const HostPlayback&, std::size_t slot);
    // EDGE-4, any thread: the filter in `slot` plays from the audio thread's
    // next call, crossfading over 5.33 ms, or once it has heard its tail
    // (waiting_frames()). A partner that has caught up starts fading in at
    // once. One still catching up finishes its wait. An idle filter first
    // hears the input kept, at up to 16 times playback speed as the budget
    // allows (PERF-87). With the whole history available, 65,536 frames of
    // tail and Latency take at least 4,096 frames. A second idle filter
    // starts catching up after the first has faded in.
    // The one that played is what it is compared with from then on. The newest
    // request wins: one during that wait takes its place, or cancels it by
    // asking for the filter that plays, and one during a crossfade starts at the
    // frame after it. False, and nothing changes, for an empty slot.
    bool select(std::size_t slot) noexcept;
    // EDGE-4, audio thread: the same for the host's own controls, which may
    // select only what was prepared for them (HostPlayback::offered).
    bool host_select(std::size_t slot) noexcept;
    // EDGE-4, any thread: how many requests for a slot there were so far, and
    // the slot asked for last.
    std::uint64_t requests() const noexcept;
    std::size_t chosen_slot() const noexcept;
    // EDGE-4, control thread, serialized with replace() and publish(): the slot
    // to be heard and the one it is compared with, as select() leaves them.
    struct Slots {
        std::size_t plays;
        std::optional<std::size_t> beside;
        bool operator==(const Slots&) const = default;
    };
    Slots slots() const noexcept;
    // EDGE-4, control thread, serialized with replace() and publish(): empties
    // a slot; if it played, the one it is compared with takes over as if
    // selected. False, and no change, for an empty slot or the only filter.
    bool remove(std::size_t slot) noexcept;
    // EDGE-4, any thread: the slot heard now.
    std::size_t playing_slot() const noexcept;
    // EDGE-4, any thread: Match levels. While on, every filter held that has a
    // loudness is turned down to the one that is quietest at its gain, idle or
    // not, so that changing the partner changes no level. Each keeps its own
    // through a crossfade, and the match follows Gain and Gain mode at the same
    // frame. Ramps over 1.33 ms.
    void set_match_levels(bool) noexcept;
    // EDGE-4, any thread: all that is heard ramps to silence over 1.33 ms, stays
    // silent for at least `frames`, covering both filters' remaining waits,
    // the crossfade and any speaker delays, and ramps back. A filter published
    // or selected after this call takes over in the silence, so nobody hears
    // whether anything changed.
    // reset() ends it.
    void pause(std::size_t frames) noexcept;
    // Control thread, serialized with publication. Keep a blind round silent
    // through preparation, including if it takes longer than half a second.
    // Unlike pause(), a queued or active blind pause survives reset().
    // Its guard can finish before the audio thread takes the draw.
    class BlindPause {
      public:
        explicit BlindPause(HostProcessor* processor) noexcept;
        ~BlindPause();
        // The old processor must stay silent until the host retires it.
        void hand_over(HostProcessor& next) noexcept;
        BlindPause(const BlindPause&) = delete;
        BlindPause& operator=(const BlindPause&) = delete;

      private:
        HostProcessor* processor_;
    };
    // replace() in two steps, so an adapter can check between them that the
    // request is still the newest (LV2-2). prepare() builds and plans the
    // filter off the audio thread and may throw; publish() hands it to the
    // audio thread exactly as replace() does and cannot fail. A Replacement
    // that is never published is simply discarded. Control calls, serialized
    // with replace() and collect(); publish only to the processor that
    // prepared it.
    class Replacement {
      public:
        Replacement(Replacement&&) noexcept;
        Replacement& operator=(Replacement&&) noexcept;
        ~Replacement();

      private:
        friend class HostProcessor;
        struct Data;
        explicit Replacement(std::unique_ptr<Data>) noexcept;
        std::unique_ptr<Data> data_;
    };
    Replacement prepare(const HostPlayback&) const;
    Replacement prepare(const HostPlayback&, std::size_t slot) const;
    void publish(Replacement&&) noexcept;
    // EDGE-4: a pair at once, one for each slot, with the slot that plays: a
    // restored comparison. False, and nothing published, for anything else.
    bool publish(Replacement&&, Replacement&&, std::size_t plays) noexcept;
    // EDGE-4, any thread: how many frames the filter published for the slot
    // that plays, or the slot selected, still waits before it is heard, or
    // empty once it is, or while no audio plays.
    std::optional<std::size_t> waiting_frames() const noexcept;
    // PLUG-119: the next publish() brings `mode` with it, which the adapter
    // stores between the two calls as the setting it gives set_gain_mode().
    // The filter published plays in that mode from its first frame, also in
    // a block whose set_gain_mode() came before the change; what plays until
    // then keeps its gain to the end of its fade, rather than ramping to its
    // own gain in that mode, which may be louder.
    // `mode` is not Manual.
    void bring_gain_mode(GainMode mode) noexcept;
    // Gain mode was chosen or restored since: the filter that takes over
    // plays in the mode set_gain_mode() gives, not the one brought.
    void drop_brought_gain_mode() noexcept;
    // Frees the filters the audio thread has retired, off it. PERF-50: a
    // thread shared by the processors of the loaded library does this
    // shortly after each replacement's crossfade too, so a replaced filter
    // is not held until a control call; adapters still call it where they
    // already hold the control side.
    void collect() noexcept;
    // PERF-50: whether a retired filter is waiting to be freed. Any thread.
    bool has_retired() const noexcept;
    void reset() noexcept;
    void set_bypass(bool) noexcept;
    // PLUG-10, audio thread, like set_bypass: the gain in decibels (clamped
    // to min_gain_db..max_gain_db) and the mix (0 to 1, ignored for unequal
    // counts). Each change ramps over 1.33 ms (64 frames at 48 kHz, PLUG-17).
    void set_gain_db(double) noexcept;
    void set_mix(double) noexcept;
    // PLUG-10, audio thread: which gain plays. Estimated and Clip-safe play
    // the gains the playing filter's HostPlayback carried (0 dB where it
    // carried none, as filter_playback() gives), ramping like a Gain change;
    // a filter whose figure is absent plays silence in that mode. During a replacement each filter
    // plays at its own figure, so the crossfade covers the change.
    void set_gain_mode(GainMode) noexcept;
    // EDGE-14 and EDGE-26, audio thread: HostSettings::match_loudness and
    // width. Each change ramps as Gain's and Mix's do; neither does anything
    // to a filter it does not suit.
    void set_match_loudness(bool) noexcept;
    void set_width(double) noexcept;
    // PLUG-10, control thread, serialized with replace() and publish(): new
    // figures for the filter published last (or built with). Its engine keeps playing with its
    // history, so nothing is interrupted; the gain ramps like a Gain change. Does not allocate or
    // block.
    void update_gains(const FilterGains&, std::size_t slot = 0) noexcept;
    // EDGE-4: the same for HostPlayback's level_db and offset_db.
    void update_level(const std::optional<double>& level_db, double offset_db,
                      std::size_t slot = 0) noexcept;
    // EDGE-20, control thread, serialized with the calls above: what each
    // output plays, whatever filter plays and under bypass too. One set for
    // all of them, which the audio thread takes at the start of its next
    // call, so outputs changed together change at the same frame. Factors
    // ramp over 1.33 ms, through zero for polarity; a delay crossfades to the
    // new one over 5.33 ms. Outputs past the end of the span are neutral
    // (their samples untouched), ones past the processor's are ignored, and
    // a value out of range is brought within it. Before any audio since
    // construction or reset the set plays from the first frame. A new
    // processor is neutral: give it the settings before it plays. Does not
    // allocate or block.
    // `after`: a publications() count, for settings that come with that
    // filter. Until it plays alone, the one it replaces gone from the
    // output's delay too, no output gets louder or changes its delay or
    // polarity; what gets quieter does so at once. The rest starts at the
    // next frame. Give them before publishing
    // the filter, which may play from the next call.
    void set_outputs(std::span<const HostOutputPlay>, std::uint64_t after = 0) noexcept;
    // The rate it was built for, which is its filter's.
    int sample_rate() const noexcept;
    // The longest HostOutputPlay::delay at `rate`: max_output_delay_ms.
    static std::size_t max_output_delay_frames(int rate) noexcept;
    // EDGE-20: "Never play unfiltered sound". While true every filter plays as
    // one without a dry signal: bypass is silence and Mix is
    // ignored. Ramps over 1.33 ms from the audio thread's next call, whatever
    // HostPlayback::dry says; an output with a delay (set_outputs()) still
    // plays what its delay holds, so it falls silent that much later, as it
    // does after mute() and silence(). An instance with no filter falls
    // silent whole (HostPlayback::unfiltered). Turned off with `after`, it
    // stays on until that publication plays alone, as for set_outputs().
    // Control thread, serialized with set_outputs().
    void set_never_unfiltered(bool, std::uint64_t after = 0) noexcept;
    // EDGE-4, control thread: whether the host is refused No filter
    // (HostPlayback::guarded), once the user has turned Never play unfiltered
    // sound on or off. A load brings its own, which
    // counts only once it is accepted (HostPlayback::never_unfiltered).
    void withhold_unfiltered(bool) noexcept;
    // PLUG-38, control thread, serialized with replace() and publish(): for a
    // playback whose filters HostFilter found to be ones this processor holds
    // (HostPlayback::held), and a processor that has counted no faults since the
    // last clear_faults(), passes their gains and levels to update_gains() and
    // update_level() and returns true: the filter plays on with its history,
    // and settings applied afterwards ramp as usual. The one to be heard is
    // selected, as by select(), the one to compare runs beside it, and a slot
    // the playback does not name is emptied (EDGE-4). Otherwise changes
    // nothing and returns false, and the adapter calls replace(). Adapters
    // call it where a restored state or preset may hold the filter already
    // playing (docs/develop/plugin-contract.md#scope-of-each-change). Does
    // not block, and allocates only to let go of the input kept for a bank
    // that had three filters or more.
    // EDGE-4: it refuses to change which one plays when `playback` changes a
    // level or brings settings other than those in use: they would act on the
    // one that plays now, until the other is heard. Nor does it change anything
    // while a filter waits. HostPlayback::left_alone allows both, as what is left
    // of a comparison keeps its level.
    bool keep(const HostPlayback& playback) noexcept;
    // PLUG-39: what an install callback does with what HostFilter::load()
    // gives it: keep() when it can, otherwise replace(), which may throw.
    void play(const HostPlayback& playback);
    // Audio thread: the current filter ramps to silence over 1.33 ms (or is
    // silent at once, before any audio since construction or reset) and
    // stays silent until a filter published after this call takes over,
    // which then fades in from silence as any replacement does; one published
    // before it (still waiting for the audio thread) is silenced too. The
    // filter's dry signal (bypass and Mix's dry share) ramps and stays silent
    // with it, with one output too: a failed first load passes nothing
    // (PLUG-23, dry_signal()).
    // For a failure the audio thread finds itself: LV2's run() refusing an
    // empty instance's first load (no worker, or a full worker queue). The
    // control side uses silence().
    void mute() noexcept;
    // The same for publications up to `through`, a count publications()
    // returned. An adapter that decides to mute from a flag its control side
    // clears before publishing reads the count first, then the flag, so a
    // filter published after the flag was cleared is never silenced. A count
    // older than the filter already playing mutes only the filter it is
    // still fading out, if that was published up to the count.
    void mute(std::uint64_t through) noexcept;
    // Control side (ROBUST-3): mute() for a failure the control side finds,
    // a failed first load, without allocating, locking or throwing, so the
    // silence cannot fail when memory has run out. The audio thread mutes at
    // the start of its next process() call, before it adopts a pending
    // filter: one published before this call stays silent, one published
    // after it takes over. With no audio since construction or reset, that
    // next call is silent from its first frame; otherwise the filter ramps to
    // silence over 1.33 ms (64 frames at 48 kHz). A call already running when this one is made
    // may still play a filter it adopted.
    void silence() noexcept;
    // The same for publications up to `through`, a count publications()
    // returned before a later publication (PLUG-42: HostFilter::load()
    // keeping a filter that does not suit the host reads the count, publishes
    // its silent playback, then calls this): what played before mutes over
    // 1.33 ms, also when the audio thread has already begun fading it out
    // for the later publication, which takes over as any replacement does.
    void silence(std::uint64_t through) noexcept;
    // Audio thread: how many filters replace() and publish() have handed
    // over so far.
    std::uint64_t publications() const noexcept;
    // EDGE-4, control thread: which of them the filter to be heard came with,
    // 0 for the one the processor was built with.
    std::uint64_t playing_publication() const noexcept;
    // LV2-10: a number no other processor built in the process has, from 1,
    // so a reader that adopts processors from a PlayingProcessor can tell a
    // new one from the one it played before, even if the new one occupies
    // the freed one's memory. Any thread.
    std::uint64_t serial() const noexcept {
        return serial_;
    }
    // The Latency (HostSettings::latency) it was built with.
    std::size_t latency_frames() const noexcept;
    // EDGE-13: the filter's own delay the dry signal has beside that: that of
    // the playback it was built with, while its settings report it; else 0.
    std::size_t filter_delay_frames() const noexcept;
    // Both together: what the host is told.
    std::size_t reported_latency_frames() const noexcept {
        return latency_frames() + filter_delay_frames();
    }
    // EDGE-13, control thread: whether `playback`, under the settings that
    // come with it if any do, can replace what plays without a change to
    // filter_delay_frames(), which needs a new processor: keep() keeps
    // nothing for one that cannot, and prepare() without a slot refuses it
    // (std::invalid_argument).
    bool same_filter_delay(const HostPlayback& playback) const noexcept;
    // The same for HostSettings::report_filter_delay alone, with the filter
    // published last: true once it is in use, or false, with nothing changed,
    // when that takes a new processor.
    bool set_report_filter_delay(bool) noexcept;
    std::size_t tail_frames() const noexcept;
    // PLUG-10: the output meters (HostMeters), all of one moment: a reading
    // that overlaps the audio thread's change of them is read again. Control
    // side: allocates, and may wait briefly for the audio thread.
    HostMeters meters() const;
    // PLUG-10, on the audio thread, without locking or allocating (LV2's
    // meter ports, written in run()): the loudest output's level now, and
    // the samples over full scale on every output since the reset.
    float output_level() const noexcept;
    std::uint64_t output_overs() const noexcept;
    // PLUG-10, any thread, without locking or allocating: asks for the peaks,
    // the counts of samples over full scale and the frames to start afresh
    // (the window's Clear Peaks; HostFilter::load() after an accepted load).
    // The audio thread, their only writer, starts them at its next chunk;
    // until then meters() and output_overs() give them as reset. The level
    // now carries on.
    void reset_meters() noexcept;
    // EDGE-23, on the audio thread, without locking or allocating: one host
    // callback took `spent` of Convolver's own processing for `frames`
    // frames (HostMeters::processing). A call over the time of the largest
    // block the processor was built for is an overrun. reset_meters() starts
    // the counts afresh at the next call. offline_call(): a call of an
    // offline render came and was not timed.
    void count_time(std::chrono::nanoseconds spent, std::size_t frames) noexcept;
    void offline_call() noexcept;
    // DIAG-1: the faults process() has counted since construction. Any thread,
    // also while audio runs: each count is read on its own, so a snapshot
    // taken during a call may show one count of it and not another.
    HostFaults faults() const noexcept;
    // DIAG-1, the one place where an accepted load starts the fault count
    // afresh. Control side: takes a snapshot of faults() and makes it the
    // baseline that the audio-side calls below measure from, and returns it
    // for HostFilter::load(), which observes from the same snapshot.
    HostFaults clear_faults() noexcept;
    // Control side: while the status shows a load failure, which comes first
    // (host_status()), the audio thread must not show Fault over it.
    // HostFilter's calls that change it pass HostFilter::failure_shown().
    void hold_fault_signal(bool held) noexcept;
    // Any thread: faults counted since the last clear_faults() (all of them,
    // for a processor never cleared).
    bool faults_since_clear() const noexcept;
    // Audio thread: true when faults arrived since the last clear_faults(),
    // the adapter has not shown them yet, and no load failure holds the
    // signal. After the adapter has shown Fault, it calls fault_signalled(),
    // so each clear shows Fault at most once.
    bool fault_to_signal() const noexcept;
    void fault_signalled() noexcept;
    // Audio thread: counts a call the adapter refused before process()
    // because it does not match the host's setup (HostFaults::invalid_call),
    // so that it shows as a fault like one process() refuses.
    void refuse_call() noexcept;
    // Missing input channels mean silence; null output channels are discarded.
    // In-place input/output is supported. Nonfinite input/output is silenced.
    // False means invalid dimensions, with no state advance or output
    // guarantee. Each problem is counted in faults(). The engines take the
    // checked input as it is (PERF-7: detail::EngineAccess::process_checked), so they
    // cannot fail. The whole call flushes subnormal floats to zero (x86-64 and
    // AArch64) and restores the host thread's floating-point mode on return.
    bool process(std::span<const float* const>, std::span<float* const>, std::size_t) noexcept;
    bool process(std::span<const double* const>, std::span<double* const>, std::size_t) noexcept;
    // PERF-7, audio thread: after process(), bit c is set when every sample
    // it wrote to output c (c < 64) was zero, so an adapter can flag silent
    // outputs without reading them again (VST3 silenceFlags, the Audio
    // Unit's kAudioUnitRenderAction_OutputIsSilence). A null output channel
    // counts as what it would have held. After a call with no frames every
    // bit is set; after a refused call (false) none is.
    std::uint64_t silent_outputs() const noexcept;

  private:
    struct Impl;
    class Reclaimer; // PERF-50.
    std::unique_ptr<Impl> impl_;
    std::uint64_t serial_;
};
} // namespace convolver
