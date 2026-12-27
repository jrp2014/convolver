// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-20: an instance's output settings (HostOutputs): what a user's edit
// makes of them, and the same in words, for the log, the report and the
// messages. Private to the plug-in library. Outputs are
// numbered from 0 here and from 1 in every text.
#include "convolver/host.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace convolver {
// One thing the user does to the outputs in a window. It says what to do and
// not what every setting then is, so that two edits made close together, or
// from an older report, never undo each other.
struct OutputEdit {
    enum class Kind : std::uint8_t {
        mute,       // `on`
        solo,       // `on`; the other outputs' solos stay.
        polarity,   // `on`: inverted.
        trim,       // `value`, dB
        delay,      // `value`, ms
        name,       // `name`; empty for none.
        reset,      // Every setting of `output` but its name.
        reset_all,  // The same for every output, unused ones too.
        clear_solo, // Every solo.
        protect,    // `on`: "Never play unfiltered sound".
        note_read   // HostFilter::outputs_note() was read.
    };
    Kind kind = Kind::note_read;
    std::size_t output = 0; // For the kinds up to `reset`.
    bool on = false;
    double value = 0;
    std::string name{};
    bool operator==(const OutputEdit&) const = default;
};
// What came of one.
struct OutputEdited {
    Advice refused{};     // Why it changed nothing; empty when it was carried out.
    bool project = false; // The project to save changed: the host must hear.
};
// `outputs` after `edit`, and the same object when it changes nothing, so that
// lifting a mute that is not there does not count as adjusting an output.
HostOutputs edited(HostOutputs outputs, const OutputEdit& edit);
// Why `edit` cannot be carried out; empty when it can. The windows ask before
// they send one, and the instance again.
Advice output_edit_error(const OutputEdit& edit);
// An edit as bytes, for the Audio Unit's property; decoding gives nothing for
// bytes that are not exactly one.
std::string encode_output_edit(const OutputEdit& edit);
std::optional<OutputEdit> decode_output_edit(std::string_view bytes);
} // namespace convolver
namespace convolver::detail {
// "Out 5, Left treble", or "Out 5" without a name of the user's.
std::string output_name(std::size_t output, const HostOutputs&);
// What output `output` does, but for solo: "muted, -3.0 dB, 0.46 ms (22 samples),
// inverted"; empty while it is neutral. The samples only at a known `rate`.
std::string output_words(std::size_t output, const HostOutputs&, int rate);
// Every output from `first` to before `last` that is not neutral, each with
// its name: "Out 5, Left treble: muted; Out 6: -3.0 dB". Empty for none.
std::string outputs_words(const HostOutputs&, int rate, std::size_t first = 0,
                          std::size_t last = max_host_outputs);
// The outputs soloed, by name: "Out 1, Out 2".
std::string soloed_words(const HostOutputs&);
// What a load that turns `before` into `after` should tell the user
// (HostFilter::outputs_note()): a mute or the protection it lifts, and
// settings that `kept` left alone while the filter that plays, once `from`
// and now `to` (null for none), feeds its outputs differently; with what was
// `unread` of earlier loads and still holds.
HostOutputsNote outputs_load_note(const HostOutputsNote& unread, const HostOutputs& before,
                                  const HostOutputs& after, const Configuration* from,
                                  const Configuration* to, bool kept);
// For the log, a sentence for each output that changed, for solo and for the
// protection; empty when nothing did.
std::string outputs_changed_line(const HostOutputs& before, const HostOutputs& after, int rate);
// For the lines that say what plays: every setting that is not neutral, as
// sentences that start with a space; empty for none.
std::string outputs_sentences(const HostOutputs&, int rate);
// Gives `processor` what `outputs` plays, in place of `before`, with the
// publication `after` (HostProcessor::set_outputs()). Allocates nothing.
void give_outputs(HostProcessor& processor, const HostOutputs& outputs, const HostOutputs& before,
                  std::uint64_t after) noexcept;
} // namespace convolver::detail
