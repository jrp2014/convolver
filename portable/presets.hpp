// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Preset files for every plug-in format, from one encoded host state (PLUG-3).
// The same CNVS bytes go into each container, so a filter sounds the same in
// VST3, AU and LV2. Nothing here needs a plug-in SDK. Control-thread only.
#include "convolver/host.hpp"
#include "convolver_identities.hpp"
#include "vst3_controller_state.hpp"
#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace convolver::presets {
enum class Format { vst3, au, lv2 };
std::string_view format_name(Format); // "VST3", "AU" or "LV2"
// By file name: .vstpreset, .aupreset, or a .lv2 bundle folder (NAME.preset.lv2).
std::optional<Format> format_for(const std::filesystem::path&);

// Take just one filter or list for a new comparison, without its old settings.
// Empty for a preset with no filter or with several.
std::optional<HostSlot> comparison_slot(HostState&&, std::string_view file_name);

// Permanent names (owner's decision, 22 October 2026): AU-2 and LV2-2 read
// the encoded host state (bare, without VST3's length prefix) from these.
// The AU ClassInfo dictionary keeps Apple's standard keys (an empty "data", so
// AUBase::RestoreState still works and the unit's settings keep their values)
// and adds:
inline constexpr std::string_view au_state_key = "convolver-state";
// PLUG-53: a string, the filter file's name (with its extension, never its
// folder), so the window can show it while the preset's own name
// (HostState::preset_name) heads the window. Absent when unknown; versions
// before PLUG-53 ignore it.
inline constexpr std::string_view au_filter_name_key = "convolver-filter-name";
// LV2 state property, an atom:Chunk (xsd:base64Binary in Turtle): the base URI
// from plugins/identities.json followed by this.
inline constexpr std::string_view lv2_state_suffix = "state";
std::string lv2_state_uri();

std::string vst3_class_id(); // 32 uppercase hex digits, as in .vstpreset headers
// PLUG-31: the controller state that names the filter of `state` as the
// window does after a file is chosen (PLUG-22): `file_name` (the filter
// file's name with its extension, never its folder) with the filter's
// identity. None (two empty strings) without a filter, or for a name that is
// empty, not valid UTF-8, or longer than max_filter_name_bytes.
vst3::ControllerState vst3_filter_name(const HostState&, std::string_view file_name);
// A .vstpreset holds the little-endian length and encoded state in 'Comp',
// byte-identical to Steinberg's PresetFile::savePreset.
// With a name, the preset also holds it as the 'Cont' chunk (the controller
// state), as savePreset writes it with a controller stream.
std::vector<std::byte> vst3_preset(const HostState&, const vst3::ControllerState& name = {});
// Reads the 'Comp' chunk of any .vstpreset for our processor class, including
// those hosts save with other chunks. Every version-1 state is accepted.
HostState read_vst3_preset(std::span<const std::byte>);
// The name in a .vstpreset's 'Cont' chunk, or none when it has no such chunk
// or the chunk is not a Convolver controller state. Call it after
// read_vst3_preset accepted the same bytes.
vst3::ControllerState read_vst3_filter_name(std::span<const std::byte>);
// PLUG-26: a .vstpreset file as convolver-preset and the plug-in windows
// read it (one reader, so a preset that converts also loads): the file's
// bytes, at most max_vst3_preset_file_bytes, through read_vst3_preset, and
// the filter file name its 'Cont' chunk keeps while that still names the
// same filter (vst3_filter_name), or empty. Throws std::runtime_error (an
// advice text naming the file) when the file cannot be opened or is too
// large, and as read_vst3_preset (NewerHostState, std::invalid_argument)
// when it is not a Convolver preset or is damaged.
inline constexpr std::size_t max_vst3_preset_file_bytes = max_host_state_bytes + 4096;
struct Vst3PresetFile {
    HostState state;
    std::string filter_name;
};
Vst3PresetFile read_vst3_preset_file(const std::filesystem::path&);

// AU: an XML property list (.aupreset) that the host gives to ClassInfo.
// `filter_file_name` goes under au_filter_name_key, left out when empty,
// longer than max_filter_name_bytes, not valid UTF-8 or holding control
// characters.
std::string au_preset(const HostState&, std::string_view name,
                      std::string_view filter_file_name = {});

// LV2: a preset bundle (folder) with manifest.ttl and preset.ttl. The preset
// applies to the fixed layout whose channel counts match the filter.
struct Lv2Preset {
    std::string plugin_uri, manifest, preset;
};
// The fixed layout for these counts, or none (LV2 publishes only those).
const identity::Layout* lv2_layout(std::size_t inputs, std::size_t outputs);
Lv2Preset lv2_preset(const HostState&, std::string_view name);

std::string base64(std::span<const std::byte>);

// The refusal of a filter with more channels than the plug-ins take, so a
// tool can add what to use instead.
struct ChannelLimit : std::invalid_argument {
    using std::invalid_argument::invalid_argument;
};
// Checks that the state can be written in this format, with an explanatory
// message otherwise (channel limits, as ChannelLimit; LV2 layouts, preset
// names, the saved state's size).
void check_writable(Format, const HostState&, std::string_view name);
// The part of check_writable about the name AU and LV2 presets are listed
// by, which needs no filter: convolver-preset checks it before reading one,
// as a command-line mistake (DIAG-35). Nothing to check for a .vstpreset.
void check_listed_name(Format, std::string_view name);
// PERF-28: one state to write as presets in several formats, checked once
// for each format (check_writable, which throws as it does) and encoded
// once, before any file is created; every container then holds the same
// encoded bytes. It keeps what the writers need besides those bytes (PLUG-59:
// the LV2 layout and the filter's identity for a .vstpreset), not the state,
// which need not outlive it. `name` is the AU or LV2 preset's name.
class PresetData {
  public:
    PresetData(const HostState& state, std::span<const Format> formats, std::string_view name);
    // Creates the file (or LV2 folder) for one of the checked formats; never
    // replaces an existing entry. A partly written LV2 folder is removed
    // again. `filter_file_name` is the filter file's name, which a
    // .vstpreset (vst3_filter_name) and an .aupreset (au_filter_name_key)
    // keep.
    void write(Format, const std::filesystem::path&, std::string_view filter_file_name = {}) const;
    // The LV2 layout write() uses, once LV2 was checked; otherwise none.
    const identity::Layout* lv2_layout() const noexcept {
        return lv2_layout_;
    }

  private:
    std::string name_;
    std::vector<Format> formats_;
    std::vector<std::byte> encoded_;
    const identity::Layout* lv2_layout_ = nullptr;
    std::string filter_identity_; // For a .vstpreset's filter name; empty without a filter.
};
} // namespace convolver::presets
