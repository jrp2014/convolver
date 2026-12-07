// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-3, EDGE-1: which of a list's entries plays for a sample rate and
// channel counts, written once for a list's import (config.cpp's
// import_configuration_list()) and each host start of a list kept whole
// (host.cpp), so the two never choose differently; the loader
// (load_configuration()) shares the default routings, candidate_layout()
// and default_layout(). Private to Convolver.
#include <cstddef>
#include <optional>
#include <span>

namespace convolver::detail {
// EDGE-3 (jrp, 25 November 2026): how a filter whose channels do not match a
// selection's may still play, without a configuration saying how. Only when
// the selection's inputs are 2 or more and its outputs, if given, are as many:
// - each_channel: a filter with one input and one output (a mono IR file, or
//   a configuration) filters every channel on its own, as a configuration
//   repeating its paths for each channel would;
// - true_stereo: a four-channel IR file used directly, on two channels, is a
//   true-stereo response in the order left to left, left to right, right to
//   left, right to right (Steinberg's REVerence, SIR3, IR.lv2's convert4chan).
// as_is is an exact match. An exact match always wins over these, across a
// whole list, so no list that played before plays another entry now.
enum class FilterLayout { as_is, each_channel, true_stereo };
constexpr std::optional<FilterLayout> default_layout(bool sound_file, std::size_t inputs,
                                                     std::size_t outputs, std::size_t wanted_inputs,
                                                     std::size_t wanted_outputs) noexcept {
    if (wanted_inputs < 2 || (wanted_outputs && wanted_outputs != wanted_inputs))
        return std::nullopt;
    if (inputs == wanted_inputs && outputs == wanted_inputs)
        return FilterLayout::as_is;
    if (inputs == 1 && outputs == 1)
        return FilterLayout::each_channel;
    if (sound_file && inputs == 4 && outputs == 4 && wanted_inputs == 2)
        return FilterLayout::true_stereo;
    return std::nullopt;
}
// Whether the B-format marking is what keeps such a file from playing as
// true stereo, so the advice names B-format only there.
constexpr bool b_format_refused(bool sound_file, bool ambisonic, std::size_t inputs,
                                std::size_t outputs, std::size_t wanted_inputs,
                                std::size_t wanted_outputs) noexcept {
    return ambisonic && default_layout(sound_file, inputs, outputs, wanted_inputs,
                                       wanted_outputs) == FilterLayout::true_stereo;
}
// The one decision, for loading, --inspect and the advice when nothing fits
// (jrp's review of 547e2dd, §2), of how a default routing plays a candidate
// with `rate`, `inputs` and `outputs` for the wanted rate (0: any) and
// channels: default_layout(), or nothing when the rate differs or when a
// four-channel IR file whose header marks it as Ambisonics B-format
// (`ambisonic`) would otherwise play as true stereo (EDGE-3).
constexpr std::optional<FilterLayout> candidate_layout(bool sound_file, bool ambisonic, int rate,
                                                       std::size_t inputs, std::size_t outputs,
                                                       int wanted_rate, std::size_t wanted_inputs,
                                                       std::size_t wanted_outputs) noexcept {
    if ((wanted_rate && wanted_rate != rate) ||
        b_format_refused(sound_file, ambisonic, inputs, outputs, wanted_inputs, wanted_outputs))
        return std::nullopt;
    return default_layout(sound_file, inputs, outputs, wanted_inputs, wanted_outputs);
}

// EDGE-1: what the choice needs to know of one of a list's entries.
// `ambisonic` is the file's own marking, whatever the channels wanted.
struct ListCandidate {
    int sample_rate = 0;
    std::size_t inputs = 0, outputs = 0;
    bool sound_file = false, ambisonic = false;
};
struct EntryPick {
    std::size_t index = 0; // Into the candidates.
    FilterLayout layout = FilterLayout::as_is;
};
// EDGE-1: the entry a host at `rate` (whole hertz) with `inputs` and
// `outputs` plays, as a chosen list's entry has always been chosen
// (read_filter_file()): the first with that rate and exactly those
// channels; else (PLUG-33) the first with the rate and outputs and the most
// inputs below the host's, which it reads first; else (EDGE-3) the first that
// a default routing fits. Nothing when none fits. Only the first entry of
// each kind can win, so choosing among only the entries that win for some
// rate and channels gives the same entry as choosing among all of them.
constexpr std::optional<EntryPick> pick_entry(std::span<const ListCandidate> entries, int rate,
                                              std::size_t inputs, std::size_t outputs) noexcept {
    for (std::size_t i = 0; i < entries.size(); ++i)
        if (const auto& e = entries[i];
            e.sample_rate == rate && e.inputs == inputs && e.outputs == outputs)
            return EntryPick{i, FilterLayout::as_is};
    std::size_t fewer = 0;
    for (const auto& e : entries)
        if (e.sample_rate == rate && e.outputs == outputs && e.inputs > fewer && e.inputs < inputs)
            fewer = e.inputs;
    if (fewer)
        for (std::size_t i = 0; i < entries.size(); ++i)
            if (const auto& e = entries[i];
                e.sample_rate == rate && e.inputs == fewer && e.outputs == outputs)
                return EntryPick{i, FilterLayout::as_is};
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        if (const auto layout = candidate_layout(e.sound_file, e.ambisonic, e.sample_rate, e.inputs,
                                                 e.outputs, rate, inputs, outputs))
            return EntryPick{i, *layout};
    }
    return std::nullopt;
}
} // namespace convolver::detail
