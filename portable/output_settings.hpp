// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-20: an instance's output settings (HostOutputs) in words, for the log,
// the report and the messages. Private to the plug-in library. Outputs are
// numbered from 0 here and from 1 in every text.
#include "convolver/host.hpp"
#include <cstddef>
#include <cstdint>
#include <string>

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
// and now `to` (null for none), feeds its outputs differently.
std::string outputs_load_note(const HostOutputs& before, const HostOutputs& after,
                              const Configuration* from, const Configuration* to, bool kept);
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
