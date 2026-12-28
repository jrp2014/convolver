// SPDX-License-Identifier: GPL-2.0-or-later
#include "output_settings.hpp"
#include "advice.hpp"
#include "decimal_text.hpp"
#include "host_common.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace convolver {
namespace {
// The settings of output `c`, neutral past the last one held.
HostOutputSettings settings_of(std::size_t c, const HostOutputs& o) {
    return o.settings && c < o.settings->size() ? (*o.settings)[c] : HostOutputSettings{};
}
std::string trim_text(double db) {
    return detail::signed_text(detail::fixed_text(db, 1)) + " dB";
}
// Whether `from` and `to` feed their outputs from the same inputs. An empty
// instance has fed them from no filter, so any filter differs from it.
bool feeds_alike(const Configuration& from, const Configuration& to) {
    if (from.output_channels != to.output_channels)
        return false;
    // For each output, a bit for each input that reaches it.
    const auto fed = [](const Configuration& c) {
        const auto words = (c.input_channels + 63) / 64;
        std::vector<std::vector<std::uint64_t>> outputs(c.output_channels,
                                                        std::vector<std::uint64_t>(words));
        std::vector<std::uint64_t> inputs(words);
        for (const auto& p : c.paths) {
            std::ranges::fill(inputs, 0);
            for (const auto& route : p.inputs)
                if (route.gain != 0)
                    inputs[route.channel / 64] |= std::uint64_t{1} << (route.channel % 64);
            for (const auto& route : p.outputs)
                if (route.gain != 0)
                    for (std::size_t w = 0; w < words; ++w)
                        outputs[route.channel][w] |= inputs[w];
        }
        for (auto& o : outputs) // So that inputs no output reads do not count.
            while (!o.empty() && !o.back())
                o.pop_back();
        return outputs;
    };
    return fed(from) == fed(to);
}
} // namespace

HostOutputPlay HostOutputs::play(std::size_t c, int rate) const noexcept {
    HostOutputPlay plays;
    if (!soloed.empty() && !std::ranges::binary_search(soloed, c))
        plays.gain = 0;
    if (!settings || c >= settings->size())
        return plays;
    const auto& s = (*settings)[c];
    if (s.muted)
        plays.gain = 0;
    if (plays.gain != 0 && s.trim_db != 0)
        plays.gain = std::pow(10.0, s.trim_db / 20);
    if (s.inverted && plays.gain != 0)
        plays.gain = -plays.gain;
    plays.delay = rate > 0 && s.delay_ms > 0
                      ? static_cast<std::size_t>(std::llround(s.delay_ms * rate / 1000))
                      : 0;
    return plays;
}

Advice output_settings_error(const std::vector<HostOutputSettings>& outputs) {
    if (outputs.empty() || outputs.size() > max_host_outputs)
        return {.problem = "Convolver keeps settings for 1 to " + std::to_string(max_host_outputs) +
                           " outputs, not " + std::to_string(outputs.size()),
                .fix = "Use a filter with fewer outputs."};
    for (std::size_t c = 0; c < outputs.size(); ++c) {
        const auto& o = outputs[c];
        const auto name = "Out " + std::to_string(c + 1);
        if (!std::isfinite(o.trim_db) || o.trim_db < min_output_trim_db || o.trim_db > 0) {
            Advice why{.problem = "the trim of " + name + " must be from " +
                                  trim_text(min_output_trim_db) + " to " + trim_text(0)};
            if (o.trim_db > 0 && std::isfinite(o.trim_db)) {
                const auto by = trim_text(o.trim_db);
                why.cause = "Trim only lowers a speaker.";
                why.fix = "To raise this one by " + by + ", lower the others by " + by +
                          " and raise Gain, in Manual, by " + by + ".";
            } else {
                why.fix = "Enter a trim in that range, or mute the output.";
            }
            return why;
        }
        if (!std::isfinite(o.delay_ms) || o.delay_ms < 0 || o.delay_ms > max_output_delay_ms)
            return {.problem = "the delay of " + name + " must be from 0 to " +
                               detail::general_text(max_output_delay_ms, 3) + " ms",
                    .fix = "Enter a delay in that range. To play this speaker earlier, delay the "
                           "others instead."};
        if (!o.name.empty() &&
            (o.name.size() > max_output_name_bytes || !storable_preset_name(o.name)))
            return {.problem = "the name of " + name + " cannot be saved",
                    .cause = "A speaker's name holds at most " +
                             std::to_string(max_output_name_bytes) + " bytes of text on one line.",
                    .fix = "Enter a shorter name."};
    }
    return {};
}

namespace {
bool of_one_output(OutputEdit::Kind kind) noexcept {
    return kind <= OutputEdit::Kind::reset;
}
// `s` without what aligns the speaker.
HostOutputSettings named_only(const HostOutputSettings& s) {
    HostOutputSettings kept;
    kept.name = s.name;
    return kept;
}
} // namespace

HostOutputs edited(HostOutputs outputs, const OutputEdit& edit) {
    using Kind = OutputEdit::Kind;
    const auto c = edit.output;
    auto setting = settings_of(c, outputs);
    switch (edit.kind) {
    case Kind::mute:
        setting.muted = edit.on;
        break;
    case Kind::polarity:
        setting.inverted = edit.on;
        break;
    case Kind::trim:
        setting.trim_db = edit.value;
        break;
    case Kind::delay:
        setting.delay_ms = edit.value;
        break;
    case Kind::name:
        setting.name = edit.name;
        break;
    case Kind::reset:
        setting = named_only(setting);
        break;
    case Kind::reset_all:
        if (outputs.settings)
            for (auto& s : *outputs.settings)
                s = named_only(s);
        return outputs;
    case Kind::solo:
        if (const auto at = std::ranges::lower_bound(outputs.soloed, c);
            at != outputs.soloed.end() && *at == c) {
            if (!edit.on)
                outputs.soloed.erase(at);
        } else if (edit.on) {
            outputs.soloed.insert(at, c);
        }
        return outputs;
    case Kind::clear_solo:
        outputs.soloed.clear();
        return outputs;
    case Kind::protect:
        if (outputs.never_unfiltered.value_or(false) != edit.on)
            outputs.never_unfiltered = edit.on;
        return outputs;
    case Kind::note_read:
        return outputs;
    }
    if (setting == settings_of(c, outputs))
        return outputs;
    if (!outputs.settings)
        outputs.settings.emplace();
    if (outputs.settings->size() <= c)
        outputs.settings->resize(c + 1);
    (*outputs.settings)[c] = std::move(setting);
    return outputs;
}

Advice output_edit_error(const OutputEdit& edit) {
    if (!of_one_output(edit.kind))
        return {};
    if (edit.output >= max_host_outputs)
        return {.problem = "Convolver keeps settings for " + std::to_string(max_host_outputs) +
                           " outputs, and this is output " + std::to_string(edit.output + 1),
                .fix = "Use a filter with fewer outputs."};
    const auto after = edited({}, edit);
    return after.settings ? output_settings_error(*after.settings) : Advice{};
}

namespace {
constexpr char edit_encoding = 1; // The first byte; bump on any change.
constexpr std::size_t edit_head = 1 + 1 + 1 + 8 + 8;
void put_word(std::string& bytes, std::uint64_t n) {
    for (int i = 0; i < 8; ++i)
        bytes += static_cast<char>((n >> (8 * i)) & 0xff);
}
std::uint64_t word_at(std::string_view bytes, std::size_t at) {
    std::uint64_t n = 0;
    for (std::size_t i = 0; i < 8; ++i)
        n |= static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[at + i])) << (8 * i);
    return n;
}
} // namespace

std::string encode_output_edit(const OutputEdit& edit) {
    std::string bytes{edit_encoding, static_cast<char>(edit.kind), edit.on ? '\1' : '\0'};
    put_word(bytes, edit.output);
    put_word(bytes, std::bit_cast<std::uint64_t>(edit.value));
    return bytes + edit.name;
}

std::optional<OutputEdit> decode_output_edit(std::string_view bytes) {
    if (bytes.size() < edit_head || bytes.size() > edit_head + max_output_name_bytes ||
        bytes[0] != edit_encoding || static_cast<unsigned char>(bytes[2]) > 1)
        return std::nullopt;
    const auto kind = static_cast<unsigned char>(bytes[1]);
    if (kind > static_cast<unsigned char>(OutputEdit::Kind::note_read))
        return std::nullopt;
    const auto output = word_at(bytes, 3);
    if (output >= max_host_outputs)
        return std::nullopt;
    return OutputEdit{static_cast<OutputEdit::Kind>(kind), static_cast<std::size_t>(output),
                      bytes[2] != 0, std::bit_cast<double>(word_at(bytes, 11)),
                      std::string(bytes.substr(edit_head))};
}

namespace detail {
std::string output_name(std::size_t output, const HostOutputs& outputs) {
    auto name = "Out " + std::to_string(output + 1);
    if (const auto s = settings_of(output, outputs); !s.name.empty())
        name += ", " + s.name;
    return name;
}

std::string output_words(std::size_t output, const HostOutputs& outputs, int rate) {
    const auto s = settings_of(output, outputs);
    std::vector<std::string> words;
    if (s.muted)
        words.emplace_back("muted");
    if (s.trim_db != 0)
        words.push_back(trim_text(s.trim_db));
    if (s.delay_ms > 0) {
        const auto samples = outputs.play(output, rate).delay;
        words.push_back(
            fixed_text(s.delay_ms, 2) + " ms" +
            (rate > 0 ? " (" + std::to_string(samples) + (samples == 1 ? " sample)" : " samples)")
                      : std::string()));
    }
    if (s.inverted)
        words.emplace_back("inverted");
    return joined(words, ", ");
}

std::string outputs_words(const HostOutputs& outputs, int rate, std::size_t first,
                          std::size_t last) {
    std::vector<std::string> words;
    for (auto c = first; outputs.settings && c < std::min(last, outputs.settings->size()); ++c)
        if (const auto text = output_words(c, outputs, rate); !text.empty())
            words.push_back(output_name(c, outputs) + ": " + text);
    return joined(words, "; ");
}

std::string soloed_words(const HostOutputs& outputs) {
    std::vector<std::string> names;
    for (const auto c : outputs.soloed)
        names.push_back(output_name(c, outputs));
    return joined(names, "; ");
}

namespace {
std::string note_text(const HostOutputsNote& note, const HostOutputs& after) {
    std::vector<std::string> notes;
    if (!note.unmuted.empty()) {
        std::vector<std::string> names;
        for (const auto& [output, name] : note.unmuted)
            names.push_back(name);
        notes.push_back("The project or preset unmuted " + joined(names, "; ") + ".");
    }
    if (note.unprotected)
        notes.emplace_back("The project or preset turned Never play unfiltered sound off, so "
                           "Bypass, and Mix below 100%, can play the input unfiltered.");
    if (note.rerouted)
        notes.push_back("The speaker settings stay as they were (" + outputs_words(after, 0) +
                        "). This filter feeds its outputs differently, so check them.");
    return joined(notes, " ");
}
} // namespace

HostOutputsNote outputs_load_note(const HostOutputsNote& unread, const HostOutputs& before,
                                  const HostOutputs& after, const Configuration* from,
                                  const Configuration* to, bool kept) {
    HostOutputsNote note;
    if (!kept) // A project the host opens starts afresh.
        return note;
    for (std::size_t c = 0; before.settings && c < before.settings->size(); ++c)
        if (settings_of(c, before).muted && !settings_of(c, after).muted)
            note.unmuted.emplace_back(c, output_name(c, before));
    note.unprotected =
        before.never_unfiltered.value_or(false) && !after.never_unfiltered.value_or(false);
    const bool stay = to && after.settings == before.settings && !outputs_words(after, 0).empty();
    note.rerouted = stay && !(from && feeds_alike(*from, *to));
    note.last = note_text(note, after);
    // What was not read, unless it no longer holds.
    for (const auto& lifted : unread.unmuted)
        if (!settings_of(lifted.first, after).muted &&
            std::ranges::find(note.unmuted, lifted.first,
                              &std::pair<std::size_t, std::string>::first) == note.unmuted.end())
            note.unmuted.push_back(lifted);
    std::ranges::sort(note.unmuted);
    note.unprotected =
        note.unprotected || (unread.unprotected && !after.never_unfiltered.value_or(false));
    note.rerouted = note.rerouted || (stay && unread.rerouted);
    note.text = note_text(note, after);
    return note;
}

std::string outputs_changed_line(const HostOutputs& before, const HostOutputs& after, int rate) {
    std::vector<std::string> lines;
    const auto held = [](const HostOutputs& o) { return o.settings ? o.settings->size() : 0; };
    for (std::size_t c = 0; c < std::max(held(before), held(after)); ++c)
        if (settings_of(c, before) != settings_of(c, after)) {
            const auto words = output_words(c, after, rate);
            lines.push_back(output_name(c, after) + ": " + (words.empty() ? "neutral" : words) +
                            ".");
        }
    if (before.soloed != after.soloed)
        lines.push_back(after.soloed.empty()
                            ? std::string("Solo cleared.")
                            : "Soloed: " + soloed_words(after) + ". Every other output is silent.");
    if (before.never_unfiltered != after.never_unfiltered)
        lines.push_back(std::string("Never play unfiltered sound: ") +
                        (after.never_unfiltered.value_or(false) ? "on." : "off."));
    return joined(lines, " ");
}

std::string outputs_sentences(const HostOutputs& outputs, int rate) {
    std::string text;
    if (const auto words = outputs_words(outputs, rate); !words.empty())
        text += " Speaker settings: " + words + ".";
    if (!outputs.soloed.empty())
        text += " Soloed: " + soloed_words(outputs) + ". Every other output is silent.";
    if (outputs.never_unfiltered.value_or(false))
        text += " Never play unfiltered sound is on.";
    return text;
}
namespace {
bool adjusts(const HostOutputs& outputs) noexcept {
    return outputs.settings || !outputs.soloed.empty();
}
} // namespace

void give_outputs(HostProcessor& processor, const HostOutputs& outputs, const HostOutputs& before,
                  std::uint64_t after) noexcept {
    processor.set_never_unfiltered(outputs.never_unfiltered.value_or(false), after);
    // One that is given none does no work for them.
    if (!adjusts(outputs) && !adjusts(before))
        return;
    std::array<HostOutputPlay, max_host_outputs> plays;
    for (std::size_t c = 0; c < plays.size(); ++c)
        plays[c] = outputs.play(c, processor.sample_rate());
    processor.set_outputs(plays, after);
}
} // namespace detail

Advice HostFilter::take_outputs(HostOutputs next, HostProcessor* playing) {
    auto saved = snapshot();
    saved.outputs = next.settings;
    saved.never_unfiltered = next.never_unfiltered;
    if (auto why = host_state_size_error(saved.view()); !why.empty())
        return why;
    // EDGE-4: the other version of a file may be the one a later save holds.
    if (comparison_.before) {
        HostState both;
        both.bank = bank();
        both.outputs = next.settings;
        both.never_unfiltered = next.never_unfiltered;
        if (auto why = size_error(both); !why.empty())
            return why;
    }
    commit_outputs(std::move(next), playing);
    return {};
}

void HostFilter::commit_outputs(HostOutputs next, HostProcessor* playing) noexcept {
    touch();
    // A filter still on its way in keeps what the one before it needs.
    if (playing)
        detail::give_outputs(*playing, next, outputs_, playing->publications());
    // outputs_note() stays: an edit does not mean that it was read.
    outputs_ = std::move(next);
}

void HostFilter::outputs_note_read() noexcept {
    if (outputs_note_.text.empty())
        return;
    touch();
    outputs_note_ = {};
}

void HostFilter::give_outputs(HostProcessor& processor) const noexcept {
    detail::give_outputs(processor, outputs_, {}, 0);
}

Advice HostFilter::set_outputs(std::vector<HostOutputSettings> settings, HostProcessor* playing) {
    // One is kept even when all are neutral, so that a project saved now says
    // so (HostState::outputs).
    while (settings.size() > 1 && settings.back() == HostOutputSettings{})
        settings.pop_back();
    if (settings.empty())
        settings.emplace_back();
    if (auto why = output_settings_error(settings); !why.empty())
        return why;
    HostOutputs next = outputs_;
    next.settings = std::move(settings);
    return take_outputs(std::move(next), playing);
}

void HostFilter::set_soloed(std::vector<std::size_t> outputs, HostProcessor* playing) {
    std::ranges::sort(outputs);
    const auto repeated = std::ranges::unique(outputs);
    outputs.erase(repeated.begin(), repeated.end());
    HostOutputs next = outputs_;
    next.soloed = std::move(outputs);
    commit_outputs(std::move(next), playing);
}

Advice HostFilter::set_never_unfiltered(bool on, HostProcessor* playing) {
    HostOutputs next = outputs_;
    next.never_unfiltered = on;
    return take_outputs(std::move(next), playing);
}
} // namespace convolver
