// SPDX-License-Identifier: GPL-2.0-or-later
// Loader orchestration: list traversal and selection, reference resolution and IR
// decoding. Text grammar lives in config_parse.cpp.
#include "advice.hpp"
#include "bounded_read.hpp"
#include "config_parse.hpp"
#include "convolver/io.hpp"
#include "true_stereo.hpp"
#include <algorithm>
#include <cctype>
#include <exception>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace convolver::detail {
namespace {
// ROBUST-2: the entries or rates a message names at most. A list can hold
// thousands, and the message reaches a plug-in's log and window.
constexpr std::size_t shown_entries = 10;
void check_ir_channel(std::size_t selected, std::size_t channels, const SourceLocation& where) {
    if (selected >= channels)
        throw ConfigurationError(
            "ir-channel", where,
            {.problem = "IR channel " + std::to_string(selected) + " out of range",
             .cause = "The IR file has " + std::to_string(channels) +
                      (channels == 1 ? " channel" : " channels") + ", numbered from 0.",
             .fix = "Use " +
                    (channels == 1 ? std::string("IR channel 0")
                                   : "an IR channel from 0 to " + std::to_string(channels - 1)) +
                    ", or name an IR file with more channels."});
}
[[noreturn]] void decoded_limit(const SourceLocation& where) {
    throw ConfigurationError(
        "limit", where,
        {.problem = "decoded impulse data exceeds 64 Mi samples",
         .cause = "Convolver holds every IR sample in memory and accepts at most 64 Mi "
                  "(67108864) samples in one configuration, counting a file once for every "
                  "path that names it.",
         .fix = "Use shorter IRs (trim their silent tails), or fewer channels per file."});
}
// Decodes a whole file into the channels whose target is set (one target per
// file channel) and returns its frame count. Every decoded sample counts
// against budget, used or not.
std::size_t read_channels(SoundFile& reader, const std::vector<std::vector<float>*>& targets,
                          std::size_t& budget, const SourceLocation& where) {
    const auto channels = reader.info().channels;
    // Reject oversized files before allocating for their samples.
    if (const auto declared = reader.declared_frames()) {
        if (*declared > (max_decoded_samples - budget) / channels)
            decoded_limit(where);
        for (auto* target : targets)
            if (target)
                target->reserve(*declared);
    }
    std::vector<float> buffer(4096 * channels);
    std::size_t total = 0;
    while (const auto frames = reader.read(buffer)) {
        const auto samples = frames * channels;
        if (samples > max_decoded_samples - budget)
            decoded_limit(where);
        budget += samples;
        total += frames;
        // PERF-46: each channel's frames written in place, a mono file's
        // copied whole, rather than appended one sample at a time.
        for (std::size_t c = 0; c < channels; ++c)
            if (auto* target = targets[c]) {
                const auto start = target->size();
                target->resize(start + frames);
                const auto to = target->begin() + static_cast<std::ptrdiff_t>(start);
                if (channels == 1)
                    std::copy_n(buffer.begin(), frames, to);
                else
                    for (std::size_t f = 0; f < frames; ++f)
                        to[static_cast<std::ptrdiff_t>(f)] = buffer[f * channels + c];
            }
    }
    reader.close();
    if (total == 0)
        throw ConfigurationError("empty-ir", where,
                                 {.problem = "empty impulse response",
                                  .cause = "The IR file holds no samples.",
                                  .fix = "Export the IR again from the program that made it."});
    return total;
}
// DIAG-2: a reader's message about one IR file, under the file's name as the
// configuration spells it, with `note` added to its note.
Advice about_ir_file(const std::string& prefix, Advice a, const std::string& note = {}) {
    a.problem = prefix + a.problem;
    if (!note.empty())
        a.note += (a.note.empty() ? "" : " ") + note;
    return a;
}
// DIAG-25: a raw filter is always mono, so a reader's advice about the
// channel count or the command line's --raw-format does not apply to it.
// Only `convolver` (who: audio) has --raw-filter-format: plug-ins (host)
// and convolver-preset (options) always read 32-bit float.
Advice about_raw_filter(const std::string& spelling, Advice a, RawEncoding encoding, Chooser who) {
    const bool option = who == Chooser::audio;
    const auto name = raw_encoding_name(encoding);
    const auto type = option || name != "f32le" ? name : std::string("32-bit float");
    const bool cut = a.fix.find("channel count") != std::string::npos; // raw_incomplete_frame()
    const bool invalid =
        !cut && a.fix.find("--raw") != std::string::npos; // invalid_sample_message()
    if (cut)
        a.fix = option ? "If its samples are another type, give it with --raw-filter-format; "
                         "otherwise check whether it was cut short."
                       : "Convert it to WAV, for example with SoX, or check whether it was cut "
                         "short.";
    else if (invalid)
        a.fix = option ? "If its samples are another type, give it with --raw-filter-format."
                       : "If its samples are another type, convert it to WAV, for example with "
                         "SoX.";
    const std::string reads = who == Chooser::host      ? "Plug-ins read raw filters as mono "
                              : who == Chooser::options ? "This tool reads raw filters as mono "
                                                        : "Raw filters are read as mono ";
    return about_ir_file("raw filter '" + spelling + "': ", std::move(a),
                         reads + type +
                             (option && !cut && !invalid
                                  ? "; --raw-filter-format chooses another sample type."
                                  : "."));
}
#ifndef _WIN32
bool drive_letter(const std::string& name) {
    return name.size() >= 2 && name[1] == ':' &&
           ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= 'a' && name[0] <= 'z'));
}
// The longest trailing part of a Windows reference that exists beside owner,
// offered as a suggested replacement. It is never loaded implicitly.
std::string existing_suffix(const std::filesystem::path& owner, std::string name,
                            const FileExists& exists) {
    std::ranges::replace(name, '\\', '/');
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= name.size()) {
        const auto end = std::min(name.find('/', start), name.size());
        if (end > start)
            parts.push_back(name.substr(start, end - start));
        start = end + 1;
    }
    if (!parts.empty() && drive_letter(parts.front()))
        parts.front().erase(0, 2);
    if (!parts.empty() && parts.front().empty())
        parts.erase(parts.begin());
    for (std::size_t i = 0; i < parts.size(); ++i) {
        std::string candidate;
        for (std::size_t j = i; j < parts.size(); ++j)
            candidate += (candidate.empty() ? "" : "/") + parts[j];
        const auto path = owner.parent_path() / utf8_path(candidate);
        std::error_code ec;
        if (exists ? exists(path) : std::filesystem::is_regular_file(path, ec))
            return candidate;
    }
    return {};
}
#endif
} // namespace

std::string read_configuration_text(const std::filesystem::path& path, bool stop_at_binary) {
    std::error_code read_error;
    const auto file = open_input_file(path, read_error);
    // A folder opens on Linux and macOS and then fails to read; Windows
    // refuses to open it, as if permission were missing (DIAG-53).
    const auto folder = [&] {
        return ConfigurationError("unreadable", {path, 0, 0},
                                  {.problem = "cannot read this file",
                                   .cause = "It is a folder, not a filter file.",
                                   .fix = "Choose a filter file inside it."});
    };
    if (std::error_code ec; !file && std::filesystem::is_directory(path, ec))
        throw folder();
    if (!file) {
        // ROBUST-14: without throwing, so the error stays a ConfigurationError
        // that the loaders explain.
        auto failure = open_failure(path, read_error);
        throw ConfigurationError(
            "unreadable", {path, 0, 0},
            {.problem = "cannot read this file",
             .cause = failure ? std::move(failure->cause)
                              : "There is no file at " + utf8_string(path) + ".",
             .fix = failure ? std::move(failure->fix)
                            : "Check the name and folder (letter case counts on Linux and on "
                              "case-sensitive macOS volumes)."});
    }
    auto text = bounded_read(file.get(), read_error, max_text_bytes, 64 * 1024,
                             stop_at_binary ? not_configuration_text : nullptr);
    if (std::error_code ec; read_error && std::filesystem::is_directory(path, ec))
        throw folder();
    if (read_error)
        throw ConfigurationError(
            "unreadable", {path, 0, 0},
            {.problem = "reading this file failed",
             .cause = "Reading stopped part way through the file" + system_detail(read_error) + ".",
             .fix = "Copy the file to a local disk and try again."});
    return text;
}

namespace {
// CFG-3: a file name that is not UTF-8 text. The historical Convolver read
// .cfg text in the Windows ANSI code page, so a name with an accented letter
// saved that way (ir_\xFC.wav for ir_ü.wav in Windows-1252) reaches here.
// Convolver does not guess the code page; whether it should read
// Windows-1252 is jrp's .cfg decision (CFG-3 in TODO).
Advice not_utf8_advice(const std::filesystem::path& owner, const std::string& name,
                       const SourceLocation& where) {
    std::string_view rest = name;
    while (const auto length = utf8_character_length(rest))
        rest.remove_prefix(length);
    constexpr char digits[] = "0123456789ABCDEF";
    const auto first = static_cast<unsigned char>(rest.front());
    const std::string hex{'0', 'x', digits[first >> 4], digits[first & 15]};
    return {.problem = "the file name '" + utf8_escaped(name) + "' is not UTF-8 text",
            .cause =
                "Convolver reads configurations and lists as UTF-8 text, and byte " + hex +
                " (shown as \\x" + hex.substr(2) +
                ") cannot appear where it does in UTF-8. The file was most likely saved in a "
                "Windows code page such as Windows-1252 (often called ANSI), as older versions of "
                "Windows Notepad and the original Windows Convolver did. That turns accented "
                "letters such as \xC3\xBC into bytes that are not UTF-8, so the name cannot match "
                "the file.",
            .fix = "Open " + utf8_string(owner.filename()) +
                   " in a text editor and save it again as UTF-8 (in Windows Notepad: "
                   "File > Save As, Encoding: UTF-8), then check that the name on line " +
                   std::to_string(where.line) +
                   " reads correctly. Or rename the file it names using only unaccented letters, "
                   "digits and punctuation, and change line " +
                   std::to_string(where.line) + " to match."};
}
} // namespace

std::filesystem::path real_owner(const std::filesystem::path& owner) {
    // CFG-5 (jrp, 12 December 2026): names in a configuration or list
    // reached through a link (Carla hands plug-ins one, as LV2 state allows)
    // resolve beside the file itself, as opening it directly would, at every
    // level of a list; names beside the link are never used. Only a link to
    // a file that is there counts: a pipe's /dev/fd/N leads to no file, and
    // a linked folder holds the same files either way.
    std::error_code ec;
    if (!std::filesystem::is_symlink(owner, ec))
        return owner;
    auto real = std::filesystem::weakly_canonical(owner, ec);
    if (ec || !std::filesystem::is_regular_file(real, ec))
        return owner;
    return real;
}

// A path that is a link to a file (real_owner() follows it), absolute, for
// Auto-Reload to watch beside the file it leads to; nothing for any other.
static std::optional<std::filesystem::path> named_link(const std::filesystem::path& path) {
    if (real_owner(path) == path)
        return std::nullopt;
    std::error_code ec;
    auto named = std::filesystem::absolute(path, ec).lexically_normal();
    if (ec)
        return std::nullopt;
    return named;
}

std::filesystem::path resolve_from(const std::filesystem::path& owner, const ParsedReference& ref,
                                   [[maybe_unused]] const FileExists& exists) {
    // The historical format originated on Windows. Treat both separators alike
    // in file references, without interpreting drive letters as POSIX filenames.
    const auto& name = ref.spelling;
#ifndef _WIN32
    if (drive_letter(name) || (!name.empty() && name.front() == '\\')) {
        const auto kind = drive_letter(name)         ? "drive-letter"
                          : name.starts_with("\\\\") ? "UNC network"
                                                     : "backslash-rooted";
        Advice why{
            .problem = "Windows drive/rooted paths must be changed to relative paths on this "
                       "platform: " +
                       name,
            .cause = name + " is a " + kind + " path, which has no meaning on macOS or Linux.",
            .note = "Convolver never translates paths; relative paths work on every system."};
        const auto suggestion = existing_suffix(owner, name, exists);
        if (!suggestion.empty())
            why.fix = "A file exists at '" + suggestion +
                      "' beside this configuration: change the reference to that.";
        else
            why.fix = "Copy the file into or beside this configuration's folder and give its "
                      "path relative to this configuration (for example irs/filter.wav).";
        throw ConfigurationError("nonportable-path", ref.location, why);
    }
#endif
    auto normalized = name;
    std::ranges::replace(normalized, '\\', '/');
#ifdef _WIN32
    // CFG-3: Windows names are UTF-16, so no file has a name that is not
    // UTF-8 text. On macOS and Linux names are bytes: such a name resolves as
    // its bytes, as it always has, and is reported only when no file has it
    // (decode_impulses(), Resolver::visit()). macOS file systems refuse such
    // names, so there it is always reported.
    if (!valid_utf8(normalized))
        throw ConfigurationError("not-utf8", ref.location,
                                 not_utf8_advice(owner, name, ref.location));
#else
    if (!valid_utf8(normalized)) {
        const std::filesystem::path bytes(normalized);
        return bytes.is_absolute() ? bytes : owner.parent_path() / bytes;
    }
#endif
    const auto p = utf8_path(normalized);
    return p.is_absolute() ? p : owner.parent_path() / p;
}

bool matches(int sample_rate, std::size_t input_channels, std::size_t output_channels,
             const ConfigurationSelection& s) {
    return (!s.sample_rate || s.sample_rate == sample_rate) &&
           (!s.input_channels || s.input_channels == input_channels) &&
           (!s.output_channels || s.output_channels == output_channels);
}

SelectionCandidate Resolver::Leaf::candidate(const ConfigurationSelection& wanted) const {
    if (audio) {
        const auto info = audio->info();
        return {path,
                true,
                info.sample_rate,
                info.channels,
                info.channels,
                b_format_refused(true, audio->ambisonic(), info.channels, info.channels,
                                 wanted.input_channels, wanted.output_channels)};
    }
    const auto& cfg = document->configuration;
    return {path, false, cfg.sample_rate, cfg.input_channels, cfg.output_channels};
}

std::optional<FilterLayout> selection_layout(const SelectionCandidate& c,
                                             const ConfigurationSelection& wanted, bool defaults,
                                             bool root, bool fewer_inputs) {
    if (!defaults) {
        if (matches(c.sample_rate, c.input_channels, c.output_channels, wanted))
            return FilterLayout::as_is;
        if (!root || !wanted.input_channels)
            return std::nullopt;
    }
    if (auto layout = candidate_layout(c.sound_file, c.ambisonic, c.sample_rate, c.input_channels,
                                       c.output_channels, wanted.sample_rate, wanted.input_channels,
                                       wanted.output_channels))
        return layout;
    // PLUG-33: the host alone can place a single file on a wider input bus.
    if (!defaults && fewer_inputs && c.sample_rate == wanted.sample_rate &&
        c.output_channels == wanted.output_channels && c.input_channels > 0 &&
        c.input_channels < wanted.input_channels)
        return FilterLayout::as_is;
    return std::nullopt;
}

bool select_entries(const std::vector<SelectionCandidate>& candidates,
                    const ConfigurationSelection& wanted, bool allow_defaults,
                    const std::function<bool(bool)>& visit) {
    if (visit(false))
        return true;
    return allow_defaults &&
           std::ranges::any_of(candidates,
                               [&](const auto& c) {
                                   return selection_layout(c, wanted, true, false).has_value();
                               }) &&
           visit(true);
}

Configuration laid_out(Configuration c, FilterLayout layout, std::size_t channels) {
    if (layout == FilterLayout::each_channel)
        return on_each_channel(c, channels);
    if (layout == FilterLayout::true_stereo)
        return as_true_stereo(std::move(c));
    return c;
}

namespace {
std::string channels(std::size_t n, const char* kind = "") {
    return std::to_string(n) + ' ' + kind + (n == 1 ? "channel" : "channels");
}
std::string hertz(int rate) {
    return std::to_string(rate) + " Hz";
}
std::string wanted_text(const ConfigurationSelection& w) {
    std::string text;
    auto add = [&](const std::string& part) { text += (text.empty() ? "" : ", ") + part; };
    if (w.sample_rate)
        add(hertz(w.sample_rate));
    if (w.input_channels)
        add(channels(w.input_channels, "input "));
    if (w.output_channels)
        add(channels(w.output_channels, "output ") + " requested");
    return text;
}
std::string candidate_text(const SelectionCandidate& c) {
    if (c.sound_file)
        return "IR file, " + hertz(c.sample_rate) + ", " + channels(c.input_channels);
    return "configuration, " + hertz(c.sample_rate) + ", " + std::to_string(c.input_channels) +
           " in, " + std::to_string(c.output_channels) + " out";
}
// EDGE-3: whether a default routing would play the candidate on the wanted
// channels (default_layout()), so its channel counts are no difference.
bool laid_out_fits(const SelectionCandidate& c, const ConfigurationSelection& w) {
    return candidate_layout(c.sound_file, c.ambisonic, c.sample_rate, c.input_channels,
                            c.output_channels, 0, w.input_channels, w.output_channels)
        .has_value();
}
// Each property that differs, as "the sample rate is 44100 Hz, not 48000 Hz".
std::vector<std::string> differences(const SelectionCandidate& c, const ConfigurationSelection& w) {
    std::vector<std::string> result;
    if (w.sample_rate && w.sample_rate != c.sample_rate)
        result.push_back("its sample rate is " + hertz(c.sample_rate) + ", not " +
                         hertz(w.sample_rate));
    if (laid_out_fits(c, w))
        return result;
    if (w.input_channels && w.input_channels != c.input_channels)
        result.push_back("it takes " + channels(c.input_channels, "input ") + ", not " +
                         std::to_string(w.input_channels));
    if (w.output_channels && w.output_channels != c.output_channels)
        result.push_back("it produces " + channels(c.output_channels, "output ") + ", not " +
                         std::to_string(w.output_channels));
    // jrp's review of a404df0: say why a four-channel entry is not true stereo.
    if (c.ambisonic)
        result.push_back("its header marks it as Ambisonics B-format, so it does not play as "
                         "true stereo");
    return result;
}
std::string joined(const std::vector<std::string>& parts, const char* separator) {
    std::string text;
    for (const auto& p : parts)
        text += (text.empty() ? "" : separator) + p;
    return text;
}
// The fix for a rate no filter has, and the note that says why.
std::string resample_fix(int wanted, const std::string& available, bool list, Chooser who) {
    return std::string(list ? "Add an entry for " : "Use a filter made for ") + hertz(wanted) +
           " (with IRs recorded or designed at that rate), or " +
           (who == Chooser::host      ? "set the host's project or audio device to " + available
            : who == Chooser::options ? "choose " + available + " with --sample-rate"
                                      : "convert the audio to " + available + " first") +
           ".";
}
// PLUG-25: a plug-in's refusal for the host's rate ends its fix with the
// sentence jrp agreed (advice.hpp).
std::string playback_rate_fix(Chooser who) {
    return who == Chooser::host ? " " + std::string(host_playback_rate_fix) : std::string();
}
std::string resample_note(bool list) {
    return std::string("Convolver never resamples, so a filter only fits audio at the rate it "
                       "was made for.") +
           (list ? ""
                 : " A configuration list can hold one configuration per sample rate and "
                   "picks the matching one automatically.");
}
// Adds a sentence to an advice part.
void append(std::string& part, const std::string& sentence) {
    if (!sentence.empty())
        part += (part.empty() ? "" : " ") + sentence;
}
// `who` chose the wanted properties (explain_no_match()). For a plug-in host
// the advice names the host's settings, not command-line options. It names no
// window: the LV2 plug-in has none, and its host's file chooser loads the file.
Advice explain_one(const std::filesystem::path& filter, const SelectionCandidate& c,
                   const ConfigurationSelection& w, std::string_view subject, Chooser who) {
    const bool plugin = who == Chooser::host;
    const auto name = utf8_string(filter);
    const auto diffs = differences(c, w);
    Advice a;
    // The differences name both values, so the request is not repeated.
    a.problem = name + " cannot be used with " + std::string(subject) + ": " + joined(diffs, "; ");
    // EDGE-3: a default routing plays it on the wanted channels, so only
    // the rate can differ.
    const bool laid = laid_out_fits(c, w);
    // DIAG-14: counts that were not asked for, or that match, are no
    // difference either: a mono IR file for mono audio at another rate
    // needs only the rate, so its cause says nothing of channels.
    const bool counts_differ = (w.input_channels && w.input_channels != c.input_channels) ||
                               (w.output_channels && w.output_channels != c.output_channels);
    if (c.sound_file && (laid || !counts_differ))
        a.cause = name + " is an IR file used directly as the filter (" + hertz(c.sample_rate) +
                  ", " + channels(c.input_channels) + "), so it needs audio at " +
                  hertz(c.sample_rate) + ".";
    else if (c.sound_file)
        a.cause = name + " is an IR file used directly as the filter (" + hertz(c.sample_rate) +
                  ", " + channels(c.input_channels) +
                  "). An IR file used directly applies its first channel to the "
                  "first input channel, its second to the second, and so on, so it needs "
                  "audio with " +
                  channels(c.input_channels) +
                  "; a one-channel file filters every channel, and a four-channel file plays "
                  "as true stereo on two channels.";
    else
        a.cause = name + " is a configuration for " + hertz(c.sample_rate) + " audio with " +
                  channels(c.input_channels, "input ") + " and " +
                  channels(c.output_channels, "output ") +
                  " (the first three numbers on its first non-comment line).";
    if (w.sample_rate && w.sample_rate != c.sample_rate) {
        append(a.fix, resample_fix(w.sample_rate, hertz(c.sample_rate), false, who));
        a.note = resample_note(false);
    }
    const bool channels_differ =
        !laid && ((w.input_channels && w.input_channels != c.input_channels) ||
                  (w.output_channels && w.output_channels != c.output_channels));
    if (plugin && !c.sound_file && channels_differ) {
        // A host sets both counts: one cause and one fix for the two.
        const auto counts = [](std::size_t in, std::size_t out) {
            return channels(in, "input ") + " and " + channels(out, "output ");
        };
        append(a.cause,
               "The host gives the plug-in " + counts(w.input_channels, w.output_channels) + ".");
        const auto other = " (a configuration list can hold one for each layout).";
        // DIAG-39: on a mono track, the stereo track first, since GarageBand
        // has no routing settings to give the plug-in two channels.
        if (w.input_channels == 1 && w.output_channels == 1 && c.input_channels == 2 &&
            c.output_channels == 2) {
            append(a.fix, "Put Convolver on a stereo track, or load a configuration made for " +
                              counts(w.input_channels, w.output_channels) + other);
            append(a.note, detail::mono_track_note);
        } else {
            append(a.fix, "Give the plug-in " + counts(c.input_channels, c.output_channels) +
                              " in the host's track or routing settings, or load a configuration "
                              "made for " +
                              counts(w.input_channels, w.output_channels) + other);
        }
    } else if (!laid && w.input_channels && w.input_channels != c.input_channels) {
        if (c.sound_file && c.ambisonic) {
            // EDGE-3: four channels on two, but marked as B-format.
            append(a.cause, "Its header marks it as Ambisonics B-format, which has to be "
                            "decoded for speakers, so Convolver does not play it as true "
                            "stereo.");
            append(a.fix, "If it is a true-stereo response (left to left, left to right, right "
                          "to left, right to right), save it again as a plain four-channel "
                          "WAV, or use a configuration (.cfg) that routes its four channels.");
        } else if (c.sound_file && c.input_channels == 4 && w.input_channels == 2 &&
                   w.output_channels && w.output_channels != 2) {
            // EDGE-18: it is already a four-channel file; the outputs asked
            // for are what stops true stereo.
            append(a.cause, "A four-channel IR file plays on two channels as true stereo, which "
                            "has two outputs, not " +
                                std::to_string(w.output_channels) + ".");
            append(a.fix, std::string(plugin ? "Give the plug-in two outputs in the host's track "
                                               "or routing settings"
                                             : "Ask for 2 output channels, or omit "
                                               "--output-channels") +
                              ", or use a configuration (.cfg) that routes its four channels to " +
                              channels(w.output_channels, "output ") + ".");
        } else if (c.sound_file) {
            append(a.fix, "Use an IR file with one channel per input channel (" +
                              std::to_string(w.input_channels) + ")" +
                              (w.input_channels == 2 ? ", a four-channel true-stereo file" : "") +
                              " or one channel for all of them, or a configuration (.cfg) that "
                              "says which IR channel filters which input and where the result "
                              "goes.");
        } else if (who == Chooser::options) {
            append(a.fix, "--input-channels asked for " + channels(w.input_channels, "input ") +
                              ". Use a configuration with that input count (its second header "
                              "number), or omit --input-channels.");
        } else {
            append(a.cause, "The audio must have exactly as many channels as the "
                            "configuration's input count.");
            append(a.fix, "Use a configuration written for " +
                              channels(w.input_channels, "input ") +
                              ", or a configuration list containing one for each channel layout "
                              "you use.");
        }
    }
    // A host always sets both counts: for a sound file whose input advice
    // already covers equal counts, the output advice would only repeat it.
    // On the command line too: dropping --output-channels would not help, as
    // a B-format file asked for 2 in and 2 out showed (jrp's review of
    // d6d03ec9, EDGE-18).
    const bool covered = c.sound_file && w.input_channels != c.input_channels &&
                         w.input_channels == w.output_channels;
    if (laid) {
        // EDGE-3: the counts fit through a default routing.
    } else if (w.output_channels && w.output_channels != c.output_channels && plugin && !covered &&
               c.sound_file) {
        append(a.cause,
               "The host gives the plug-in " + channels(w.output_channels, "output ") + ".");
        append(a.fix, "An IR file used directly always has as many outputs as inputs: use a "
                      "configuration (.cfg) to produce a different number, or give the "
                      "plug-in as many outputs as inputs in the host's track or routing "
                      "settings.");
    } else if (w.output_channels && w.output_channels != c.output_channels && !plugin && !covered) {
        append(a.cause, "--output-channels asked for " + channels(w.output_channels, "output ") +
                            (c.sound_file ? ", but an IR file used directly always has as "
                                            "many outputs as inputs."
                                          : "."));
        append(a.fix, c.sound_file ? "Use a configuration (.cfg) to produce a different number of "
                                     "outputs, or omit --output-channels."
                                   : "Use a configuration with that output count (its third header "
                                     "number), or omit --output-channels.");
    }
    // After the channel advice, so the fix's own steps come first.
    if (w.sample_rate && w.sample_rate != c.sample_rate)
        a.fix += playback_rate_fix(who);
    return a;
}
} // namespace

NamedSettings no_match_names(bool list, const std::vector<SelectionCandidate>& candidates,
                             const ConfigurationSelection& w) {
    const bool rate_asked = w.sample_rate != 0;
    const bool channels_asked = w.input_channels != 0 || w.output_channels != 0;
    if (candidates.empty()) // "names no IR file or configuration": neither.
        return {};
    if (list || candidates.size() != 1) // wanted_text() names all that is asked.
        return {rate_asked, channels_asked};
    // explain_one(): its differences, and a cause that names the channels
    // only when they are among them.
    const auto& c = candidates.front();
    const bool counts_differ = (w.input_channels && w.input_channels != c.input_channels) ||
                               (w.output_channels && w.output_channels != c.output_channels);
    return {rate_asked && w.sample_rate != c.sample_rate,
            channels_asked && !laid_out_fits(c, w) && (counts_differ || c.ambisonic)};
}
Advice explain_no_match(const std::filesystem::path& filter, bool list,
                        const std::vector<SelectionCandidate>& candidates,
                        const ConfigurationSelection& w, std::string_view subject, Chooser who) {
    if (!list && candidates.size() == 1)
        return explain_one(filter, candidates.front(), w, subject, who);
    const bool plugin = who == Chooser::host;
    const auto name = utf8_string(filter);
    if (candidates.empty())
        return {.problem = "the configuration list " + name + " names no IR file or configuration",
                .cause = "Every line of a list names a configuration or IR file to choose "
                         "from, and this one names none.",
                .fix = "Add a line for each filter, one per sample rate or channel layout."};
    std::string criteria = "sample rate and input channel count";
    if (w.output_channels)
        criteria = "sample rate, input channel count and output channel count";
    Advice a;
    a.problem =
        (candidates.size() == 1
             ? std::string("the only filter in the configuration list ") + name + " does not match "
             : "none of the " + std::to_string(candidates.size()) +
                   " filters in the configuration list " + name + " matches ") +
        std::string(subject) + " (" + wanted_text(w) + ")";
    // The default routings apply only where they can (default_layout()):
    // two or more inputs and as many outputs, or outputs not asked for.
    const bool defaults =
        w.input_channels >= 2 && (!w.output_channels || w.output_channels == w.input_channels);
    a.cause =
        "A list uses the first entry whose " + criteria + " equal these" +
        (defaults ? "; if none does, the first with the rate that has one input and one "
                    "output, which filters every channel" +
                        std::string(w.input_channels == 2
                                        ? ", or that is a four-channel IR file, which plays as "
                                          "true stereo"
                                        : "")
                  : std::string()) +
        ". Entries checked, in order:";
    constexpr auto shown = shown_entries;
    for (std::size_t i = 0; i < candidates.size() && i < shown; ++i) {
        const auto& c = candidates[i];
        a.cause += "\n  " + utf8_string(c.path) + " (" + candidate_text(c) +
                   "): " + joined(differences(c, w), "; ");
    }
    if (candidates.size() > shown)
        a.cause += "\n  ... and " + std::to_string(candidates.size() - shown) + " more";
    const auto any = [&](auto predicate) {
        return std::any_of(candidates.begin(), candidates.end(), predicate);
    };
    if (w.sample_rate &&
        !any([&](const SelectionCandidate& c) { return c.sample_rate == w.sample_rate; })) {
        std::vector<int> rates;
        for (const auto& c : candidates)
            if (std::ranges::find(rates, c.sample_rate) == rates.end())
                rates.push_back(c.sample_rate);
        // As with the entries, at most `shown` rates (ROBUST-2).
        const auto named = std::min(rates.size(), shown);
        std::string available;
        for (std::size_t i = 0; i < named; ++i)
            available += (i == 0 ? "" : i + 1 == rates.size() ? " or " : ", ") + hertz(rates[i]);
        if (const auto others = rates.size() - named; others == 1)
            available += " or the list's one other rate";
        else if (others > 1)
            available += " or one of the list's " + std::to_string(others) + " other rates";
        a.fix = "No entry is for " + hertz(w.sample_rate) + ". " +
                resample_fix(w.sample_rate, available, true, who) + playback_rate_fix(who);
        a.note = resample_note(true);
    } else if (w.input_channels && !any([&](const SelectionCandidate& c) {
                   return matches(c.sample_rate, c.input_channels, c.output_channels,
                                  {w.sample_rate, w.input_channels, 0});
               })) {
        a.fix = "No entry takes " + channels(w.input_channels, "input ") +
                (w.sample_rate ? " at " + hertz(w.sample_rate) : std::string()) +
                ". Add one to the list, or " +
                (plugin ? "give the plug-in as many inputs as an entry takes in the host's "
                          "track or routing settings."
                 : who == Chooser::options ? "choose an entry's input count with --input-channels."
                                           : "use audio with a channel count an entry accepts.");
    } else if (w.output_channels) {
        a.fix = "Entries exist for the sample rate and input channels, but none produces " +
                channels(w.output_channels, "output ") + ". Add one to the list, or " +
                (plugin ? "give the plug-in an entry's output count in the host's track or "
                          "routing settings."
                        : "omit --output-channels to take the first entry that matches the "
                          "input.");
    } else {
        a.fix = "Add an entry that matches, or choose the entry you want directly.";
    }
    return a;
}

Configuration configuration_graph(const ParsedConfiguration& parsed) {
    Configuration cfg;
    cfg.sample_rate = parsed.sample_rate;
    cfg.input_channels = parsed.input_channels;
    cfg.output_channels = parsed.output_channels;
    cfg.channel_mask = parsed.channel_mask;
    for (const auto& d : parsed.input_delays)
        cfg.input_delays.push_back(d.frames);
    for (const auto& d : parsed.output_delays)
        cfg.output_delays.push_back(d.frames);
    for (const auto& p : parsed.paths) {
        FilterPath filter;
        for (const auto& r : p.inputs)
            filter.inputs.push_back({r.channel, r.gain});
        for (const auto& r : p.outputs)
            filter.outputs.push_back({r.channel, r.gain});
        cfg.paths.push_back(std::move(filter));
    }
    return cfg;
}

static std::string lower_extension(const std::filesystem::path& path) {
    auto extension = utf8_string(path.extension());
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension;
}

bool raw_filter_name(const std::filesystem::path& path) {
    const auto extension = lower_extension(path);
    return extension == ".pcm" || extension == ".raw";
}
// sound_file_header decides whether the content is a sound file, so a .pcm or
// .raw file with a header is read through that header, as it always was.
bool raw_filter(const std::filesystem::path& resolved, const SoundFiles& reader) {
    return raw_filter_name(resolved) && !reader.recognised(resolved);
}

namespace {
// A filter file decoded once for every path of one configuration that names it
// (PERF-6). Its channels are handed to the paths only after every path has
// passed its checks, so nothing is copied for a configuration that fails.
struct DecodedFile {
    AudioInfo info{};
    std::vector<std::size_t> paths; // Indices in the configuration, in file order.
    std::optional<std::size_t> declared;
    std::size_t frames = 0;
    bool raw = false;
    std::vector<std::vector<float>> channels; // Empty for channels no path names.
    std::vector<std::size_t> uses;            // Paths that take each channel.
};
} // namespace

std::vector<DecodedIr> decode_impulses(const ParsedDocument& doc, Configuration& cfg,
                                       std::size_t& budget, const SoundFiles& reader,
                                       RawEncoding raw_encoding, Chooser who) {
    const auto& parsed = doc.configuration;
    const auto real = real_owner(doc.source);
    std::vector<DecodedIr> result(parsed.paths.size());
    std::map<std::filesystem::path, DecodedFile> files;
    std::vector<DecodedFile*> sources;
    sources.reserve(parsed.paths.size());
    // Group the channels to decode, retaining each reference's own spelling.
    // An earlier file may fail first, so report a bad name only at its turn.
    std::exception_ptr bad_name;
    try {
        for (std::size_t i = 0; i < parsed.paths.size(); ++i) {
            auto& name = result[i].resolved;
            name = resolve_from(real, parsed.paths[i].ir);
            auto& file = files[name];
            file.paths.push_back(i);
            sources.push_back(&file);
        }
    } catch (const ConfigurationError&) {
        bad_name = std::current_exception();
    }
    for (std::size_t i = 0; i < sources.size(); ++i) {
        const auto& path = parsed.paths[i];
        const auto& resolved = result[i].resolved;
        auto& file = *sources[i];
        if (file.paths.front() != i) {
            // Checked and charged as if the file were decoded again, so the
            // limits, and the configurations they reject, stay as they were.
            const auto channels = file.info.channels;
            check_ir_channel(path.ir_channel, channels, path.channel_location);
            if ((file.declared && *file.declared > (max_decoded_samples - budget) / channels) ||
                file.frames > (max_decoded_samples - budget) / channels)
                decoded_limit(path.ir.location);
            budget += file.frames * channels;
            continue;
        }
        std::unique_ptr<SoundFile> ir;
        const bool raw = raw_filter(resolved, reader);
        // DIAG-26: a folder is there, so it is neither "not found" nor, for a
        // name that says raw, a damaged raw filter.
        const auto folder = [&] {
            std::error_code ec;
            return ConfigurationError(
                "unreadable-asset", path.ir.location,
                {.problem = "IR file '" + path.ir.spelling + "' is a folder, not a sound file",
                 .cause = "The name on line " + std::to_string(path.ir.location.line) +
                          " leads to the folder " +
                          utf8_string(std::filesystem::absolute(resolved, ec)) + ".",
                 .fix = "Name the IR file inside it, relative to the configuration's folder."});
        };
        if (std::error_code ec; raw && std::filesystem::is_directory(resolved, ec))
            throw folder();
        // Appended to errors about a file whose name says raw but whose content
        // was read as a sound file, so the user knows why.
        const std::string read_as_sound =
            !raw && raw_filter_name(resolved)
                ? "The name ends like a raw filter's, but the content starts like a sound file, "
                  "so Convolver read it as one; if it is headerless samples that happen to look "
                  "like a header, convert it to WAV, for example with SoX."
                : "";
        try {
            ir = raw ? reader.open_raw(resolved, RawSpec{cfg.sample_rate, 1}, raw_encoding)
                     : reader.open(resolved);
        } catch (const std::exception& e) {
            std::error_code ec; // On failure absolute() returns an empty path.
            // DIAG-26: a raw filter that cannot even be opened (permissions,
            // a sandbox) is unreadable, and the sample-type advice is beside
            // the point; one that opens but fails to read is damaged.
            if (raw && std::filesystem::is_regular_file(resolved, ec))
                throw std::ifstream(resolved, std::ios::binary).is_open()
                    ? ConfigurationError(
                          "damaged-asset", path.ir.location,
                          about_raw_filter(path.ir.spelling, advice_of(e), raw_encoding, who))
                    : ConfigurationError(
                          "unreadable-asset", path.ir.location,
                          about_ir_file("raw filter '" + path.ir.spelling + "': ", advice_of(e)));
            // The file is there but the reader cannot read it (damaged, or
            // a codec its build lacks): the path hint below would mislead.
            if (!raw && std::filesystem::is_regular_file(resolved, ec))
                throw ConfigurationError("unreadable-asset", path.ir.location,
                                         about_ir_file("IR file '" + path.ir.spelling + "': ",
                                                       advice_of(e), read_as_sound));
            // CFG-3: a name that is not UTF-8, which no file has.
            if (!valid_utf8(path.ir.spelling))
                throw ConfigurationError(
                    "not-utf8", path.ir.location,
                    not_utf8_advice(doc.source, path.ir.spelling, path.ir.location));
            // Includes a bare "-": standard input cannot be an IR file.
            if (path.ir.spelling == "-")
                throw ConfigurationError(
                    "missing-asset", path.ir.location,
                    {.problem = "IR file '-': standard input cannot be an IR file",
                     .cause = "A configuration names each IR by its file name.",
                     .fix = "Write the IR file's name, relative to the configuration's folder."});
            // DIAG-26: a folder is there, so "not found" would mislead; so
            // would it for a path the system will not let the host look at
            // (a sandboxed host, a folder that may not be searched), where
            // whether the file is there cannot be told (ROBUST-14).
            const auto where = utf8_string(std::filesystem::absolute(resolved, ec));
            if (std::filesystem::is_directory(resolved, ec))
                throw folder();
            std::error_code status_error;
            static_cast<void>(std::filesystem::status(resolved, status_error));
            if (access_refused(status_error)) {
                // AU-22: a folder Apple's Audio Unit hosting process never reads.
                auto service = hosting_service_advice(resolved, system_reason(status_error));
                throw ConfigurationError(
                    "unreadable-asset", path.ir.location,
                    {.problem =
                         "IR file '" + path.ir.spelling + "' cannot be read: permission denied",
                     .cause = service
                                  ? std::move(service->cause)
                                  : "The system did not let this program look at " + where +
                                        " or a folder above it, so it cannot tell whether the file "
                                        "is there" +
                                        system_reason(status_error) + ".",
                     .fix = service ? std::move(service->fix) : std::string(permissions_fix)});
            }
            if (status_error && status_error != std::errc::no_such_file_or_directory)
                throw ConfigurationError(
                    "unreadable-asset", path.ir.location,
                    {.problem = "cannot check IR file '" + path.ir.spelling + "'",
                     .cause =
                         "The system could not check " + where + system_detail(status_error) + ".",
                     .fix = "Check the path and the drive, then try again."});
            const auto owner = utf8_string(doc.source.filename());
            // CFG-5: a configuration reached through a link names IRs beside
            // the file the link leads to; say so, as the folder differs.
            std::string linked;
            if (real != doc.source)
                linked = " itself, " + utf8_string(real) + ", not to the link " +
                         utf8_string(std::filesystem::absolute(doc.source, ec)) +
                         " that leads to it";
            throw ConfigurationError(
                "missing-asset", path.ir.location,
                {.problem = "IR file '" + path.ir.spelling + "' not found",
                 .cause = "There is no file at " +
                          utf8_string(std::filesystem::absolute(resolved, ec)) +
                          ". IR file names are relative to the folder that holds " +
                          (owner.empty() ? std::string("the configuration") : owner) + linked + ".",
                 .fix = "Correct the name on line " + std::to_string(path.ir.location.line) +
                        ", or put the IR file in that folder.",
                 .note = "Letter case counts on Linux and on case-sensitive macOS volumes."});
        }
        const auto info = ir->info();
        if (info.sample_rate != cfg.sample_rate)
            throw ConfigurationError(
                "rate-mismatch", path.ir.location,
                {.problem = "the IR file's sample rate differs from the configuration's (" +
                            std::to_string(info.sample_rate) + " Hz file, " +
                            std::to_string(cfg.sample_rate) + " Hz configuration)",
                 .cause = "Every IR a configuration names must have the sample rate on its "
                          "first line.",
                 .fix = "Use an IR made at " + std::to_string(cfg.sample_rate) +
                        " Hz, or change the configuration's first number to " +
                        std::to_string(info.sample_rate) + " if every IR it names is at that rate.",
                 .note = "Convolver never resamples IRs." +
                         (read_as_sound.empty() ? "" : " " + read_as_sound)});
        check_ir_channel(path.ir_channel, info.channels, path.channel_location);
        // Decode every channel that this and later paths name, so the file is
        // read once. A later path naming a channel the file lacks fails when
        // its turn comes, as before.
        file.info = info;
        file.declared = ir->declared_frames();
        file.raw = raw;
        file.channels.resize(info.channels);
        file.uses.resize(info.channels);
        for (const auto j : file.paths)
            if (parsed.paths[j].ir_channel < info.channels)
                ++file.uses[parsed.paths[j].ir_channel];
        std::vector<std::vector<float>*> targets(info.channels);
        for (std::size_t c = 0; c < info.channels; ++c)
            if (file.uses[c])
                targets[c] = &file.channels[c];
        try {
            file.frames = read_channels(*ir, targets, budget, path.ir.location);
        } catch (const ConfigurationError&) {
            throw;
        } catch (const std::runtime_error& e) {
            throw ConfigurationError(
                "damaged-asset", path.ir.location,
                raw ? about_raw_filter(path.ir.spelling, advice_of(e), raw_encoding, who)
                    : about_ir_file("IR file '" + path.ir.spelling + "': ", advice_of(e)));
        }
    }
    if (bad_name)
        std::rethrow_exception(bad_name);
    // Every path passed: copy each channel to its paths, the last taking it.
    for (std::size_t i = 0; i < sources.size(); ++i) {
        auto& file = *sources[i];
        result[i].info = file.info;
        result[i].frames = file.frames;
        if (file.raw)
            result[i].raw = raw_encoding;
        const auto channel = parsed.paths[i].ir_channel;
        auto& samples = file.channels[channel];
        cfg.paths[i].impulse = file.uses[channel] > 1 ? samples : std::exchange(samples, {});
        --file.uses[channel];
    }
    return result;
}

Configuration decode_audio_filter(SoundFile& audio, std::size_t& budget,
                                  const SourceLocation& where) {
    const auto info = audio.info();
    Configuration cfg;
    cfg.sample_rate = info.sample_rate;
    cfg.input_channels = cfg.output_channels = info.channels;
    cfg.input_delays.resize(info.channels);
    cfg.output_delays.resize(info.channels);
    cfg.paths.resize(info.channels);
    for (std::size_t c = 0; c < info.channels; ++c) {
        cfg.paths[c].inputs.push_back({c, 1});
        cfg.paths[c].outputs.push_back({c, 1});
    }
    try {
        std::vector<std::vector<float>*> targets;
        for (auto& p : cfg.paths)
            targets.push_back(&p.impulse);
        read_channels(audio, targets, budget, where);
    } catch (const ConfigurationError&) {
        throw;
    } catch (const std::runtime_error& e) {
        throw ConfigurationError("damaged-asset", where, advice_of(e));
    }
    return cfg;
}

ConfigurationError refused_sound_file(const std::filesystem::path& path, Advice reason) {
    // The reader writes "cannot read sound file PATH: why" or "cannot open
    // sound file PATH" on the problem line.
    const auto name = " " + utf8_string(path);
    auto& problem = reason.problem;
    const auto end = std::min(problem.find('\n'), problem.size());
    const auto at = problem.find(name);
    if (at < end && (at + name.size() == end || problem[at + name.size()] == ':'))
        problem.erase(at, name.size());
    return ConfigurationError("unreadable-asset", {path, 0, 0}, std::move(reason));
}

Resolver::Sources Resolver::from(const SoundFiles& reader) {
    Sources files;
    files.before_read = reader.before_read;
    files.probe_text_first = reader.probe_text_first;
    files.open_audio = [&reader](const std::filesystem::path& p) -> std::unique_ptr<SoundFile> {
        try {
            return reader.open(p);
        } catch (const std::exception& e) {
            // DIAG-6: a file with a container marker is very likely a sound
            // file, so keep the reader's reason; visit() still tries it as
            // text, since a list's first entry could start with "FORM".
            if (header_marker(p) == HeaderMarker::container)
                throw RefusedSoundFile(advice_of(e));
            return nullptr; // Bounded text validation distinguishes configs from damaged audio.
        }
    };
    return files;
}

Resolver::Resolver(Visitor visitor, ErrorHandler on_error, ListObserver on_list, Sources files)
    : visitor_(std::move(visitor)), on_error_(std::move(on_error)), on_list_(std::move(on_list)),
      files_(std::move(files)) {
    if (!files_.open_audio)
        throw std::invalid_argument("the configuration resolver needs a sound-file reader");
    if (!files_.read_text)
        files_.read_text = [](const std::filesystem::path& p) {
            return read_configuration_text(p);
        };
    if (!files_.canonical)
        // IO-16: a pipe's /dev/fd/N (process substitution) or /dev/stdin has
        // no canonical form on Linux, where it links to "pipe:[N]", yet it
        // exists and opens, so it is known by its absolute path instead. A
        // path that does not lead to anything, such as a symlink loop, is
        // still reported as unreadable. ROBUST-14: so is one beneath a folder
        // that may not be searched, which reading then explains
        // (read_configuration_text()), rather than as a bare file-system error.
        files_.canonical = [](const std::filesystem::path& p) {
            std::error_code ec;
            auto resolved = std::filesystem::weakly_canonical(p, ec);
            if (!ec)
                return resolved;
            std::error_code status_error;
            if (!std::filesystem::exists(p, status_error) && !access_refused(status_error))
                throw std::filesystem::filesystem_error("cannot make canonical path", p, ec);
            return std::filesystem::absolute(p).lexically_normal();
        };
}

bool Resolver::run(const std::filesystem::path& path) {
    try {
        return visit(path);
    } catch (const ConfigurationError& e) {
        if (on_error_ && on_error_(e))
            return false;
        throw;
    }
}

std::filesystem::path Resolver::canonical(const std::filesystem::path& path,
                                          const SourceLocation& where) {
    if (const auto found = canonical_paths_.find(path); found != canonical_paths_.end())
        return found->second;
    try {
        auto resolved = files_.canonical(path);
        canonical_paths_.emplace(path, resolved);
        return resolved;
    } catch (const std::filesystem::filesystem_error& e) {
        // DIAG-29: in the user's words, with the system's own in the cause.
        const auto code = e.code();
        const auto system = " (" + code.message() + ").";
        std::string cause;
        std::string fix;
        if (code == std::errc::too_many_symbolic_link_levels) {
            cause =
                "A link on the way to it points back to itself, or the links go too deep" + system;
            fix = "Check the links and folders on the way to the file, or name the file by its "
                  "own path.";
        } else if (code == std::errc::filename_too_long) {
            cause = "The path is longer than the system accepts" + system;
            fix = "Move the file to a folder with a shorter path, or give it a shorter name.";
        } else {
            cause = "The system could not work out where the path leads" + system;
            fix = "Check the folders and any links on the way to the file, or name the file by "
                  "its own path.";
        }
        throw ConfigurationError("unreadable", where,
                                 {.problem = "cannot follow the path " +
                                             utf8_string(e.path1().empty() ? path : e.path1()),
                                  .cause = cause,
                                  .fix = fix});
    }
}

std::filesystem::path Resolver::canonical_or_named(const std::filesystem::path& path) {
    try {
        return canonical(path, {});
    } catch (const ConfigurationError&) {
        return path; // Watching it as named does no harm.
    }
}

const std::vector<std::filesystem::path>& Resolver::sources() {
    for (const auto k : unresolved_)
        sources_[k] = canonical_or_named(sources_[k]);
    unresolved_.clear();
    return sources_;
}

// PERF-75: a failed AudioToolbox open can spend hundreds of milliseconds
// looking for audio formats. Try bounded text first only for ordinary
// configuration and list files. Leave streams and sound headers alone.
static bool text_candidate(const std::filesystem::path& path) {
    const auto extension = lower_extension(path);
    std::error_code ec;
    return (extension == ".cfg" || extension == ".txt") &&
           std::filesystem::is_regular_file(path, ec) && header_marker(path) == HeaderMarker::none;
}

bool Resolver::visit(const std::filesystem::path& path) {
    if (++visits_ > max_list_visits || active_.size() >= max_list_depth)
        throw ConfigurationError("limit", {path, 0, 0},
                                 {.problem = "configuration list nesting/entry limit exceeded",
                                  .cause = "Convolver follows at most " +
                                           std::to_string(max_list_depth) +
                                           " levels of lists inside lists, and at most " +
                                           std::to_string(max_list_visits) + " entries in all.",
                                  .fix = "Flatten the lists, or split them into fewer entries."});
    const auto resolved = canonical(path, {path, 0, 0});
    sources_.push_back(resolved);
    chosen_sources_.push_back(resolved);
    if (files_.before_read)
        files_.before_read(resolved);
    // CFG-5: a file reached through a link resolves its names beside the
    // file itself (resolve_from()); the link is watched too
    // (Auto-Reload), so pointing it at another file reloads the filter.
    if (auto link = named_link(path)) {
        if (files_.before_read)
            files_.before_read(*link);
        sources_.push_back(*link);
        chosen_sources_.push_back(std::move(*link));
    }
    if (!active_.insert(resolved).second)
        throw ConfigurationError(
            "cycle", {path, 0, 0},
            {.problem = "configuration list cycle: " + utf8_string(path),
             .cause = "A list names itself, directly or through another list, so choosing an "
                      "entry would never end.",
             .fix = "Remove the entry that leads back to this list."});
    struct Pop {
        std::set<std::filesystem::path>& active;
        std::filesystem::path path;
        ~Pop() {
            active.erase(path);
        }
    } pop{active_, resolved};
    std::optional<std::string> document;
    if (files_.probe_text_first && text_candidate(path))
        document = files_.read_text(path);
    std::optional<Advice> refused;
    if (!document || not_configuration_text(*document) || !valid_utf8(*document)) {
        std::unique_ptr<SoundFile> audio;
        try {
            audio = files_.open_audio(path);
        } catch (const RefusedSoundFile& e) {
            refused = e.advice();
        }
        if (audio)
            return visitor_({path, chain_, nullptr, audio.get()});
    }
    const auto text = document ? std::move(*document) : files_.read_text(path);
    // DIAG-6: a refused sound file is reported with the reader's reason, not
    // as text that is neither a configuration nor a sound file.
    if (refused && not_configuration_text(text))
        throw refused_sound_file(path, std::move(*refused));
    if (text.size() > max_total_text_bytes - text_bytes_)
        throw ConfigurationError(
            "limit", {path, 0, 0},
            {.problem = "configuration text read for one operation exceeds 16 MiB",
             .cause = "The lists and configurations reached from this file add up to more "
                      "text than Convolver reads in one go.",
             .fix = "Point at the configuration you need directly, or split the lists."});
    text_bytes_ += text.size();
    const auto doc = parse_configuration_text(text, path);
    const auto owner = real_owner(path);
    if (doc.kind == ParsedDocument::Kind::configuration) {
        const auto irs = sources_.size();
        std::vector<SourceLocation> named_at;
        for (const auto& p : doc.configuration.paths) {
            std::filesystem::path ir;
            try {
                ir = resolve_from(owner, p.ir, files_.exists);
            } catch (const ConfigurationError& e) {
                // CFG-3: on Windows a name that is not UTF-8 names no file.
                // IRs of an entry that is not chosen need not be there, so
                // it is reported only when this configuration is decoded.
                if (e.code() != "not-utf8")
                    throw;
                continue;
            }
            sources_.push_back(std::move(ir));
            named_at.push_back(p.ir.location);
        }
        // PERF-46 (jrp, 1 December 2026): an entry passed over cannot stop
        // a load, whether its IRs are missing or cannot be resolved, so they
        // are made canonical only when the visitor chooses this entry, before
        // it decodes them (Leaf::choose), with the errors resolving them
        // always gave; sources() resolves the others as far as it can.
        bool made_canonical = false;
        const std::function<void()> choose = [&] {
            if (made_canonical)
                return;
            // CFG-5: an IR named through a link is watched as the link too.
            std::vector<std::filesystem::path> links;
            for (std::size_t k = 0; k < named_at.size(); ++k) {
                if (auto link = named_link(sources_[irs + k])) {
                    if (files_.before_read)
                        files_.before_read(*link);
                    links.push_back(std::move(*link));
                }
                auto& source = sources_[irs + k];
                source = canonical(source, named_at[k]);
                if (files_.before_read)
                    files_.before_read(source);
            }
            sources_.insert(sources_.end(), links.begin(), links.end());
            made_canonical = true;
        };
        if (!visitor_({path, chain_, &doc, nullptr, &choose})) {
            if (!made_canonical)
                for (auto k = irs; k < sources_.size(); ++k)
                    unresolved_.push_back(k);
            else // EDGE-1: the import decodes entries and walks on.
                chosen_sources_.insert(chosen_sources_.end(),
                                       sources_.begin() + static_cast<std::ptrdiff_t>(irs),
                                       sources_.end());
            return false;
        }
        choose();
        chosen_sources_.insert(chosen_sources_.end(),
                               sources_.begin() + static_cast<std::ptrdiff_t>(irs), sources_.end());
        return true;
    }
    if (on_list_)
        on_list_(doc, chain_);
    // A handler sees the whole chain of enclosing lists; a rethrown error gains
    // the outer entries as it propagates.
    const auto handled = [&](const ConfigurationError& e, std::size_t outer) {
        if (!on_error_)
            return false;
        auto full = e;
        for (std::size_t i = outer; i-- > 0;)
            full.included_from(chain_[i]);
        return on_error_(full);
    };
    for (const auto& entry : doc.entries) {
        std::filesystem::path child;
        try {
            child = resolve_from(owner, entry, files_.exists);
            // CFG-3: a name that is not UTF-8 and that no file has, reported
            // where a missing entry would be (macOS and Linux; Windows
            // refuses it in resolve_from()).
            std::error_code ec;
            if (!valid_utf8(entry.spelling) &&
                !(files_.exists ? files_.exists(child) : std::filesystem::exists(child, ec)))
                throw ConfigurationError("not-utf8", entry.location,
                                         not_utf8_advice(path, entry.spelling, entry.location));
        } catch (const ConfigurationError& e) {
            // Located at the entry itself, so this list is not added to the chain.
            if (handled(e, chain_.size()))
                continue;
            throw;
        }
        chain_.push_back(entry.location);
        struct PopChain {
            IncludeChain& chain;
            ~PopChain() {
                chain.pop_back();
            }
        } pop_chain{chain_};
        try {
            if (visit(child))
                return true;
        } catch (ConfigurationError& e) {
            e.included_from(entry.location);
            if (handled(e, chain_.size() - 1))
                continue;
            throw;
        }
    }
    return false;
}
} // namespace convolver::detail

namespace convolver::detail {
namespace {
// IO-25: a list is walked only as far as the entry it chooses, so the files
// its later entries name are added here, for the command line, which refuses
// to write over any file the filter names (main.cpp): rendering with the
// first of two IRs at different rates over the second would otherwise
// destroy it. Every entry is read as a list, configuration text or sound
// file header, and none is decoded. One that is missing or cannot be read
// stops nothing, as an entry that is not chosen need not be there
// (PERF-46); like an entry passed over, it is still named. Nor is anything
// but an ordinary file opened: a later entry that names a pipe, a device or
// the standard input would otherwise stop the render waiting for it, or take
// the input audio, though the entry is never played.
void add_every_source(const std::filesystem::path& path, const SoundFiles& files,
                      std::vector<std::filesystem::path>& sources) {
    auto read = Resolver::from(files);
    const auto ordinary = [](const std::filesystem::path& p) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(p, ec))
            throw ConfigurationError(
                "unreadable", {p, 0, 0},
                {.problem = "not an ordinary file: " + utf8_string(p),
                 .cause = "A list entry after the one chosen is only checked, and "
                          "this one is not a file that can be read without waiting.",
                 .fix = "Nothing to do: the entry is not played."});
    };
    read.open_audio = [ordinary, open = std::move(read.open_audio)](const auto& p) {
        ordinary(p);
        return open(p);
    };
    read.read_text = [ordinary](const std::filesystem::path& p) {
        ordinary(p);
        return read_configuration_text(p);
    };
    Resolver resolver([](const Resolver::Leaf&) { return false; },
                      [](const ConfigurationError&) { return true; }, {}, std::move(read));
    resolver.run(path);
    for (const auto& source : resolver.sources())
        if (std::ranges::find(sources, source) == sources.end())
            sources.push_back(source);
}
} // namespace

Configuration load_configuration(const std::filesystem::path& path,
                                 const ConfigurationSelection& selection, const SoundFiles& files,
                                 const LoadOptions& load) {
    if (load.raw_filters)
        load.raw_filters->clear(); // Also empty for a sound file or on failure.
    if (selection.sample_rate < 0 || selection.sample_rate > max_sample_rate ||
        selection.input_channels > max_channel_count ||
        selection.output_channels > max_channel_count)
        throw std::invalid_argument("expected audio properties out of range");
    if (selection.raw_filter_encoding.sample == SampleType::pcm8)
        throw std::invalid_argument("raw filters have no 8-bit sample type");
    if (path == "-")
        throw std::invalid_argument("configuration must be a file");
    std::optional<Configuration> selected;
    std::size_t budget = 0; // Decoded samples across the whole operation.
    std::vector<detail::SelectionCandidate> candidates;
    bool list = false;
    // EDGE-3: the first pass takes an exact match only, in list order; the
    // second, run only when the first found none, takes the first entry that
    // a default routing fits (default_layout()), so an exact entry later in
    // a list still wins. A plug-in, and a preset made for one, keeps a
    // one-channel filter as it is: HostFilter plays it on each of the host's
    // channels, so its state plays on mono and stereo tracks alike.
    bool defaults = false;
    const bool keep_one_channel = load.plugin || load.from_options;
    const bool second_pass = selection.input_channels && load.default_layouts;
    const auto lay_out = [&](Configuration c, FilterLayout layout) {
        if (load.chosen_layout)
            *load.chosen_layout = layout;
        if (layout == FilterLayout::each_channel && keep_one_channel)
            return c;
        return detail::laid_out(std::move(c), layout, selection.input_channels);
    };
    const auto visit = [&](const detail::Resolver::Leaf& leaf) {
        const auto candidate = leaf.candidate(selection);
        if (!defaults)
            candidates.push_back(candidate);
        const auto layout =
            selection_layout(candidate, selection, defaults, leaf.chain.empty(), load.fewer_inputs);
        if (!layout)
            return false; // An unselected configuration's IRs need not be installed.
        if (leaf.audio) {
            selected = lay_out(detail::decode_audio_filter(*leaf.audio, budget, {leaf.path, 0, 0}),
                               *layout);
            return true;
        }
        const auto& parsed = leaf.document->configuration;
        (*leaf.choose)();
        auto cfg = detail::configuration_graph(parsed);
        const auto decoded = detail::decode_impulses(*leaf.document, cfg, budget, files,
                                                     selection.raw_filter_encoding,
                                                     load.plugin         ? Chooser::host
                                                     : load.from_options ? Chooser::options
                                                                         : Chooser::audio);
        if (load.raw_filters) {
            for (const auto& ir : decoded)
                if (ir.raw &&
                    std::ranges::find(*load.raw_filters, ir.resolved) == load.raw_filters->end())
                    load.raw_filters->push_back(ir.resolved);
        }
        selected = lay_out(std::move(cfg), *layout);
        return true;
    };
    if (load.chosen_layout)
        *load.chosen_layout = FilterLayout::as_is;
    if (select_entries(candidates, selection, second_pass, [&](bool second) {
            defaults = second;
            detail::Resolver resolver(
                visit, {},
                [&](const detail::ParsedDocument&, const detail::IncludeChain&) { list = true; },
                detail::Resolver::from(files));
            if (resolver.run(path) && selected) {
                if (load.source_paths) {
                    *load.source_paths = resolver.sources();
                    if (list)
                        add_every_source(path, files, *load.source_paths);
                }
                if (load.chosen_paths)
                    *load.chosen_paths = resolver.chosen_sources();
                return true;
            }
            return false;
        }))
        return std::move(*selected);
    const auto who = load.plugin         ? Chooser::host
                     : load.from_options ? Chooser::options
                                         : Chooser::audio;
    auto explanation = explain_no_match(path, list, candidates, selection,
                                        who == Chooser::host      ? "this host"
                                        : who == Chooser::options ? "the requested selection"
                                                                  : "the audio to be filtered",
                                        who);
    const auto named = detail::no_match_names(list, candidates, selection);
    throw detail::NoMatch(std::move(explanation), list, std::move(candidates), named);
}

std::vector<ImportedEntry> import_configuration_list(const std::filesystem::path& path,
                                                     const SoundFiles& files, std::size_t channels,
                                                     std::vector<std::filesystem::path>* sources) {
    if (path == "-")
        throw std::invalid_argument("configuration must be a file");
    // First every entry's rate and counts, from the lists, the
    // configurations' text and the sound files' headers alone.
    std::vector<ListCandidate> entries;
    std::vector<SelectionCandidate> checked; // For the explanation when none plays.
    bool list = false;
    const auto observe_list = [&](const ParsedDocument&, const IncludeChain&) { list = true; };
    {
        Resolver resolver(
            [&](const Resolver::Leaf& leaf) {
                const auto c = leaf.candidate({});
                checked.push_back(c);
                entries.push_back({c.sample_rate, c.input_channels, c.output_channels, c.sound_file,
                                   leaf.audio && leaf.audio->ambisonic()});
                return false;
            },
            {}, observe_list, Resolver::from(files));
        resolver.run(path);
    }
    // Then the entries a host could play: each rate's winner for every count
    // of inputs and outputs a plug-in takes.
    std::vector<bool> kept(entries.size());
    // Keep source order within each rate so ties and the fallback
    // rules stay with pick_entry. A single rate needs no extra index.
    const auto select = [&](const auto& candidates, int rate, const auto& index) {
        for (std::size_t in = 1; in <= channels; ++in)
            for (std::size_t out = 1; out <= channels; ++out)
                if (const auto pick = pick_entry(candidates, rate, in, out))
                    kept[index(pick->index)] = true;
    };
    if (!entries.empty() && std::ranges::all_of(entries, [&](const auto& e) {
            return e.sample_rate == entries.front().sample_rate;
        })) {
        select(entries, entries.front().sample_rate, [](std::size_t i) { return i; });
    } else {
        std::map<int, std::vector<std::size_t>> groups;
        for (std::size_t i = 0; i < entries.size(); ++i)
            groups[entries[i].sample_rate].push_back(i);
        std::vector<ListCandidate> candidates;
        for (const auto& [rate, indices] : groups) {
            candidates.clear();
            for (const auto i : indices)
                candidates.push_back(entries[i]);
            select(candidates, rate, [&](std::size_t i) { return indices[i]; });
        }
    }
    if (std::ranges::find(kept, true) == kept.end()) {
        // At most shown_entries of them (ROBUST-18: as ROBUST-2 limits the
        // other messages; a list can hold 4096 entries).
        std::string named;
        for (std::size_t i = 0; i < checked.size() && i < shown_entries; ++i)
            named += (named.empty() ? "" : "; ") + utf8_string(checked[i].path.filename()) + " (" +
                     candidate_text(checked[i]) + ")";
        if (checked.size() > shown_entries)
            named += "; and " + std::to_string(checked.size() - shown_entries) + " more";
        Advice explanation{
            .problem = utf8_string(path) + ": no entry plays with 1 to " +
                       std::to_string(channels) + " inputs and outputs",
            .cause = "A plug-in plays an entry with at most " + std::to_string(channels) +
                     " channels on each side. The list names " + named + ".",
            .fix = "Choose a list with an entry for 1 to " + std::to_string(channels) +
                   " channels, or render with the command-line tool, convolver, which takes more."};
        throw NoMatch(std::move(explanation), list, std::move(checked));
    }
    // Then those entries decoded, as load_configuration() decodes a chosen
    // one, in a second walk: a file changed in between refuses the list.
    std::vector<ImportedEntry> imported;
    std::size_t budget = 0; // Decoded samples across the whole import.
    std::size_t at = 0;
    const auto changed = [&] {
        return ConfigurationError("changed", {path, 0, 0},
                                  {.problem = "the configuration list changed while it was read",
                                   .cause =
                                       "A list, configuration or sound file it names was replaced "
                                       "while Convolver read it.",
                                   .fix = "Choose the list again once the files stay the same."});
    };
    Resolver resolver(
        [&](const Resolver::Leaf& leaf) {
            const auto index = at++;
            const auto c = leaf.candidate({});
            // candidate({}) reports no B-format refusal without a requested
            // layout. Compare the header's marking itself, as in the first walk.
            if (index >= entries.size() || c.path != checked[index].path ||
                c.sound_file != entries[index].sound_file ||
                (leaf.audio && leaf.audio->ambisonic()) != entries[index].ambisonic ||
                c.sample_rate != entries[index].sample_rate ||
                c.input_channels != entries[index].inputs ||
                c.output_channels != entries[index].outputs)
                throw changed();
            if (!kept[index])
                return false;
            ImportedEntry e;
            e.path = leaf.path;
            e.position = static_cast<std::uint32_t>(index + 1);
            e.sound_file = entries[index].sound_file;
            e.ambisonic = entries[index].ambisonic;
            if (leaf.audio) {
                e.filter = decode_audio_filter(*leaf.audio, budget, {leaf.path, 0, 0});
            } else {
                (*leaf.choose)();
                e.filter = configuration_graph(leaf.document->configuration);
                decode_impulses(*leaf.document, e.filter, budget, files, {}, Chooser::host);
            }
            imported.push_back(std::move(e));
            return false;
        },
        {}, {}, Resolver::from(files));
    resolver.run(path);
    if (at != entries.size())
        throw changed();
    // The lists, configurations and IR files visited, without the IRs of
    // entries not kept, which need not be there (for the window's watch).
    if (sources)
        *sources = resolver.chosen_sources();
    return imported;
}
} // namespace convolver::detail
