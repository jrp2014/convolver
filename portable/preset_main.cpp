// SPDX-License-Identifier: GPL-2.0-or-later
// convolver-preset (PLUG-3): one filter, presets for every plug-in format.
#include "advice.hpp"
#include "cli_entry.hpp"
#include "cli_files.hpp"
#include "convolver/io.hpp"
#include "convolver_version.hpp"
#include "file.hpp"
#include "filter_file.hpp"
#include "host_common.hpp"
#include "presets.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;
using convolver::detail::advice_of;
using convolver::detail::advice_text;
using convolver::detail::cli_error;
using convolver::detail::utf8_string;
using convolver::presets::Format;

// Messages start with the program's name, as the other tools' do.
constexpr const char* program = "convolver-preset: ";

constexpr const char* usage =
    "Usage: convolver-preset [--sample-rate HZ] [--input-channels N] [--output-channels N]\n"
    "                        [--whole-list] [--name NAME] INPUT NEW_PRESET [NEW_PRESET...]\n"
    "       convolver-preset --bank --slot LETTER=FILE --slot LETTER=FILE\n"
    "                        [the options above] NEW_PRESET [NEW_PRESET...]\n"
    "Writes a self-contained plug-in preset: the filter is embedded, so the preset\n"
    "keeps working if the original files move or are deleted. A .vstpreset and an\n"
    ".aupreset also keep the filter file's name, not its folder, which the\n"
    "window shows in its file details.\n"
    "  INPUT        an IR file (an impulse response in a WAV or other sound file),\n"
    "               a .cfg, a configuration list, or a .vstpreset to convert\n"
    "  NEW_PRESET   the format follows the name; each must be a new path:\n"
    "                 NAME.vstpreset   VST3 preset file\n"
    "                 NAME.aupreset    Audio Unit preset file\n"
    "                 NAME.preset.lv2  LV2 preset bundle (a folder)\n"
    "  --sample-rate, --input-channels, --output-channels\n"
    "               choose the entry of a configuration list, as the CLI does; without\n"
    "               them the preset holds the list's first entry\n"
    "  --whole-list keep a configuration list whole instead, as the plug-in window\n"
    "               does: the preset plays the entry for the host's sample rate and\n"
    "               channels. For .vstpreset and .aupreset\n"
    "  --name NAME  the preset's name: every format stores it, and the plug-in window\n"
    "               shows it as its heading; hosts list AU and LV2 presets by it\n"
    "               (at most 200 bytes of UTF-8; default: the first AU or LV2 file\n"
    "               name, or with only .vstpreset outputs the first one's, without\n"
    "               its extension)\n"
    "  --bank       a preset of two filters to compare: both play all the time, and a\n"
    "               switch between them has no gap. Match levels is on\n"
    "  --slot LETTER=FILE\n"
    "               one of the two, in slot A to H; FILE is as INPUT. The first one\n"
    "               given plays\n"
    "  --help, -h   show this help\n"
    "  --version    show this program's version\n"
    "Options may come before or after the file names.\n"
    "Exit status: 0 success, 1 failure (a file or filter problem), 2 invalid usage.\n"
    "See docs/use/presets.md.\n";

// Options are ASCII; anything else cannot match one.
template <class Char> std::string ascii(const Char* text) {
    std::string result;
    for (; *text; ++text) {
        if (static_cast<unsigned long>(*text) > 127)
            return {};
        result.push_back(static_cast<char>(*text));
    }
    return result;
}
bool positive(const std::string& text, unsigned long maximum, unsigned long& value) {
    const auto* end = text.data() + text.size();
    auto [p, error] = std::from_chars(text.data(), end, value);
    return error == std::errc{} && p == end && value > 0 && value <= maximum;
}
// The file name without its format's ending: NAME.preset.lv2, NAME.vstpreset
// and NAME.aupreset all give NAME. IO-23: only an LV2 bundle's ending has two
// parts, so Concert.preset.aupreset gives Concert.preset, as the help says.
std::string default_name(const fs::path& output, Format format) {
    auto stem = output.filename().stem();
    if (format == Format::lv2 && stem.extension() == ".preset")
        stem = stem.stem();
    return utf8_string(stem);
}
// PLUG-54 (jrp's review of 7bd024f): a name given with --name is refused,
// before anything is read or written, when the filter's state cannot hold it
// (storable_preset_name()), instead of being left out without a word. A name
// taken from a file name keeps the documented fallback.
void check_given_name(const std::string& name) {
    if (name.size() > convolver::max_preset_name_bytes)
        throw convolver::detail::UsageError(
            {.problem = "the preset name given with --name is " + std::to_string(name.size()) +
                        " bytes long; a preset keeps at most " +
                        std::to_string(convolver::max_preset_name_bytes),
             .cause =
                 "Every preset stores its name with the filter, and the plug-in window shows it as "
                 "its heading. The name is stored as UTF-8: plain English letters, digits, spaces "
                 "and punctuation take one byte each, and letters of other scripts two to four.",
             .fix = "Give a shorter name with --name."});
    if (convolver::storable_preset_name(name))
        return;
    if (std::ranges::any_of(
            name, [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == 0x7f; }))
        throw convolver::detail::UsageError(
            {.problem = "the preset name given with --name contains control characters",
             .cause =
                 "Presets cannot store tabs, line breaks or other control characters in a name.",
             .fix = "Give a plain name with --name."});
    throw convolver::detail::UsageError(
        {.problem = "the preset name given with --name cannot be stored",
         .cause = "It is not valid Unicode text (UTF-8).",
         .fix = "Give a plain name with --name."});
}
// What of a configuration list a preset holds: the entry `selection` chooses,
// or the list whole.
struct Chosen {
    convolver::ConfigurationSelection selection;
    bool selected = false; // An option chose `selection`.
    bool whole_list = false;
};
// A filter to make a preset from, read as the plug-in windows read one.
struct Input {
    convolver::HostState state;
    // PLUG-31: the name a .vstpreset keeps for the window, as a file chosen
    // there gives it (PLUG-22): the file's name with its extension.
    std::string file_name;
};
// Presets embed the decoded taps, so says what the raw filters in the filter of
// `input` with `selection` were taken to be; each file in `said` once.
void say_raw_filters(const std::vector<fs::path>& raw_filters, int sample_rate,
                     std::vector<fs::path>& said) {
    for (const auto& raw_filter : raw_filters) {
        if (std::ranges::find(said, raw_filter) != said.end())
            continue;
        said.push_back(raw_filter);
        std::cerr << program << "raw filter '" << utf8_string(raw_filter.filename())
                  << "' read as mono f32le at " << sample_rate
                  << " Hz; convert raw filters in other sample types to WAV first\n";
    }
}
Input read_input(const fs::path& named, const Chosen& chosen) {
    // IO-23: /dev/stdin or /dev/fd/N open on a file is read by the file's own
    // path, as rendering and --inspect read it (IO-17): on macOS a second
    // read through the descriptor starts where the first stopped.
    const auto input = convolver::cli::readable_path(named);
    Input result;
    auto& [state, filter_file_name] = result;
    if (convolver::presets::format_for(input) == Format::vst3) {
        if (chosen.selected)
            throw convolver::detail::UsageError(
                {.problem = "--sample-rate, --input-channels and --output-channels cannot "
                            "choose from a .vstpreset",
                 .cause = "A .vstpreset is converted as it is, whether it holds one filter or "
                          "a whole "
                          "list; these options choose an entry from a configuration list file.",
                 .fix = "Leave out those options, or make the preset from the configuration "
                        "list."});
        try {
            // PLUG-26: the reader the plug-in windows use for a chosen preset.
            auto read = convolver::presets::read_vst3_preset_file(input);
            state = std::move(read.state);
            filter_file_name = std::move(read.filter_name);
        } catch (const convolver::NewerHostState& e) {
            // Its own advice, to update Convolver (Codex's review of #538).
            auto read = advice_of(e);
            read.problem = utf8_string(input) + ": " + read.problem;
            throw convolver::detail::AdvisedError<convolver::NewerHostState>(std::move(read));
        } catch (const std::invalid_argument& e) {
            // The reader's own cause where it knows one (DIAG-29: cut short).
            auto read = advice_of(e);
            throw convolver::detail::AdvisedError<std::invalid_argument>(
                {.problem = utf8_string(input) + ": " + read.problem,
                 .cause = read.cause.empty()
                              ? "The preset is damaged, or was not saved from Convolver: only "
                                "a .vstpreset that holds a Convolver filter can be converted."
                              : std::move(read.cause),
                 .fix = "Convert a .vstpreset that a VST3 host saved from Convolver, or make the "
                        "preset from the filter itself (an IR, .cfg or configuration list)."});
        }
    } else if (chosen.whole_list) {
        // PLUG-135: as the window reads a file chosen before the host has
        // given its settings; a file that is not a list is its one filter.
        convolver::FilterFileFailure failure;
        auto read = convolver::read_filter_file(utf8_string(input), std::nullopt,
                                                convolver::detail::libsndfile_files(), failure);
        if (!read)
            throw convolver::detail::AdvisedError<std::invalid_argument>(
                std::move(failure.message));
        state = std::move(*read);
        filter_file_name = utf8_string(input.filename());
        // That read does not say which filters were raw, so each kept .cfg is
        // chosen again by its own rate and channels.
        std::vector<fs::path> said;
        const auto say = [&](const convolver::ConfigurationSelection& selection, int rate) {
            std::vector<fs::path> raw_filters;
            static_cast<void>(convolver::filter_file_state(
                input, selection, convolver::detail::libsndfile_files(),
                {.raw_filters = &raw_filters, .from_options = true}));
            say_raw_filters(raw_filters, rate, said);
        };
        if (state.list) {
            for (const auto& entry : *state.list)
                if (const auto& kept = *entry.filter; !entry.sound_file)
                    say({kept.sample_rate, kept.input_channels, kept.output_channels},
                        kept.sample_rate);
        } else if (state.configuration) {
            say({}, state.configuration->sample_rate);
        }
    } else {
        std::vector<fs::path> raw_filters, said;
        // The step the plug-ins use for a file chosen in their window (PLUG-9).
        state = convolver::filter_file_state(input, chosen.selection,
                                             convolver::detail::libsndfile_files(),
                                             {.raw_filters = &raw_filters, .from_options = true});
        filter_file_name = utf8_string(input.filename());
        say_raw_filters(raw_filters, state.configuration->sample_rate, said);
    }
    return result;
}
// EDGE-4: a filter for one of a bank's slots.
struct Slot {
    std::uint32_t letter;
    fs::path file;
};
char letter_of(const convolver::HostSlotHead& s) {
    return static_cast<char>('A' + s.letter);
}
// The comparison a preset with --bank holds: the first slot given plays.
Input compared(const std::vector<Slot>& slots, const Chosen& chosen) {
    convolver::HostBank bank;
    for (const auto& given : slots) {
        auto input = read_input(given.file, chosen);
        auto& state = input.state;
        if (!state.configuration && !state.list)
            throw convolver::detail::AdvisedError<std::invalid_argument>(
                {.problem = utf8_string(given.file) +
                            (state.bank ? " holds filters to compare already" : " holds no filter"),
                 .fix = "Give each --slot a file with one filter: an IR, a .cfg, a configuration "
                        "list or a .vstpreset."});
        convolver::HostSlot slot;
        slot.letter = given.letter;
        slot.name = state.preset_name;
        slot.preset_name = !slot.name.empty();
        slot.source = convolver::slot_source_name(input.file_name);
        if (state.list) {
            slot.kind = convolver::HostSlotHead::Kind::list;
            slot.list = std::move(state.list);
        } else {
            slot.filter =
                std::make_shared<const convolver::Configuration>(std::move(*state.configuration));
        }
        bank.slots.push_back(std::move(slot));
    }
    // No host plays both unless one filter suits the other's rate and channels.
    const auto beside = [](const convolver::HostSlot& one, const convolver::HostSlot& other) {
        const auto& c = *one.filter;
        return convolver::suits_host(*other.filter,
                                     {c.sample_rate, c.input_channels, c.output_channels});
    };
    if (const auto &a = bank.slots[0], &b = bank.slots[1];
        a.filter && b.filter && !beside(a, b) && !beside(b, a)) {
        const auto made_for = [](const convolver::HostSlot& s) {
            return std::string(1, letter_of(s)) + " is for " +
                   std::to_string(s.filter->sample_rate) + " Hz with " +
                   convolver::detail::counts(s.filter->input_channels, s.filter->output_channels);
        };
        throw convolver::detail::AdvisedError<std::invalid_argument>(
            {.problem = "the two filters cannot play on the same track",
             .cause = made_for(a) + ", and " + made_for(b) + ".",
             .fix = "Choose two filters for the same sample rate and channels."});
    }
    bank.playing = bank.slots[0].letter;
    bank.partner = bank.slots[1].letter;
    bank.match_levels = true;
    Input result;
    result.file_name = bank.slots[0].source;
    std::ranges::sort(bank.slots, {}, &convolver::HostSlot::letter);
    result.state.bank = std::make_shared<const convolver::HostBank>(std::move(bank));
    return result;
}
// `slots`: with --bank, in place of `input`.
int make_presets(const fs::path& input, const std::vector<Slot>& slots,
                 const std::vector<fs::path>& outputs, const Chosen& chosen, std::string name) {
    std::vector<fs::path> created;
    try {
        if (!name.empty())
            check_given_name(name);
        std::vector<Format> formats;
        for (const auto& output : outputs) {
            auto format = convolver::presets::format_for(output);
            if (!format)
                throw convolver::detail::UsageError(
                    {.problem =
                         utf8_string(output) + ": the preset format is not known from this name",
                     .cause = "convolver-preset chooses the format by the name's ending.",
                     .fix = "End the name with .vstpreset (VST3), .aupreset (AU) or .preset.lv2 "
                            "(an LV2 preset folder)."});
            formats.push_back(*format);
            // PERF-37: an output that exists is refused before the filter is
            // read, decoded and encoded; writing still creates each one only
            // if it is new.
            if (convolver::detail::output_exists(output, *format == Format::lv2))
                throw convolver::detail::AdvisedError<std::invalid_argument>(
                    {.problem = utf8_string(output) + " already exists",
                     .cause = "convolver-preset writes only to new paths, so it never replaces a "
                              "preset.",
                     .fix = "Choose another name, or remove the old preset first."});
        }
        // The name hosts show for AU and LV2 presets (hosts show a .vstpreset
        // by its file name): by default the first of those outputs' file
        // names.
        for (std::size_t i = 0; name.empty() && i < outputs.size(); ++i)
            if (formats[i] != Format::vst3)
                name = default_name(outputs[i], formats[i]);
        // DIAG-35: a name AU or LV2 presets cannot store comes from the command
        // line (--name or an output's file name), so it is refused as a usage
        // mistake before the filter is read.
        try {
            for (const auto format : formats)
                convolver::presets::check_listed_name(format, name);
        } catch (const std::invalid_argument& e) {
            throw convolver::detail::UsageError(advice_of(e));
        }
        auto [state, filter_file_name] =
            slots.empty() ? read_input(input, chosen) : compared(slots, chosen);
        // PLUG-53: the preset's own name in its state, the same in every
        // format, which heads the plug-in window: that name, or with only
        // .vstpreset outputs the first one's file name. A name from a file
        // name is left out when it cannot be stored (HostState::preset_name);
        // a --name that cannot was refused above.
        const auto preset_name =
            name.empty() && !outputs.empty() ? default_name(outputs[0], formats[0]) : name;
        state.preset_name = convolver::storable_preset_name(preset_name) ? preset_name : "";
        // Check every format and every output before writing any, so a refused
        // one leaves nothing. Each format is checked once and the state encoded
        // once for all of them (PERF-28).
        std::optional<convolver::presets::PresetData> data;
        try {
            data.emplace(state, formats, name);
        } catch (const convolver::presets::ChannelLimit& e) {
            throw convolver::detail::AdvisedError<std::invalid_argument>(
                {.problem = advice_of(e).problem,
                 .fix = "Use the command-line tool, convolver, for filters with more channels."});
        }
        for (std::size_t i = 0; i < outputs.size(); ++i) {
            data->write(formats[i], outputs[i], filter_file_name);
            created.push_back(outputs[i]);
        }
        // Report only once every preset is written: a failure removes them all.
        for (std::size_t i = 0; i < outputs.size(); ++i) {
            std::cout << "Created self-contained " << convolver::presets::format_name(formats[i])
                      << " preset " << utf8_string(outputs[i]);
            if (formats[i] == Format::lv2) {
                std::cout << " for " << convolver::identity::lv2_base_uri << data->lv2_layout()->id
                          << "; copy the folder into an LV2 preset path such as ~/.lv2";
            }
            std::cout << '\n';
        }
        return 0;
    } catch (const std::exception& e) {
        // Remove only presets this run created, so a retry starts clean. The
        // one that failed removed itself (IO-15); name any that stayed.
        std::string kept;
        for (const auto& path : created) {
            std::error_code error;
            fs::remove_all(path, error);
            if (error || fs::symlink_status(path, error).type() != fs::file_type::not_found)
                kept += (kept.empty() ? "" : ", ") + utf8_string(path);
        }
        auto advice = advice_of(e);
        if (!kept.empty())
            convolver::detail::append(advice.note,
                                      "These presets from this run could not be removed: " + kept +
                                          "; remove them before retrying.");
        else if (!created.empty())
            convolver::detail::append(advice.note, "No presets were kept from this run.");
        std::cerr << cli_error("convolver-preset", advice_text(advice));
        // DIAG-35: 2 for a mistake on the command line itself, as the option
        // errors in run() give; 1 for a file or filter problem.
        return dynamic_cast<const convolver::detail::UsageError*>(&e) ? 2 : 1;
    }
}

int usage_error(const convolver::detail::Advice& advice) {
    std::cerr << cli_error("convolver-preset", advice_text(advice)) << usage;
    return 2;
}

} // namespace

int convolver::cli::native_run(int argc, std::filesystem::path::value_type** argv) {
    Chosen chosen;
    std::string name;
    int i = 1;
    // Options may come anywhere; an option's value is the next argument.
    std::vector<int> positional;
    bool bank = false;
    std::vector<Slot> slots;
    for (; i < argc; ++i) {
        auto option = ascii(argv[i]);
        if (option == "--help" || option == "-h") {
            std::cout << usage;
            return 0;
        }
        if (option == "--version") {
            std::cout << "convolver-preset " << CONVOLVER_VERSION_STRING << '\n';
            return 0;
        }
        if (option.rfind("--", 0) != 0) {
            positional.push_back(i);
            continue;
        }
        if (option == "--bank") {
            bank = true;
            continue;
        }
        if (option == "--whole-list") {
            chosen.whole_list = true;
            continue;
        }
        const bool rate = option == "--sample-rate", named = option == "--name",
                   slot = option == "--slot";
        if (!rate && !named && !slot && option != "--input-channels" &&
            option != "--output-channels")
            return usage_error({.problem = "invalid option: " + option,
                                .fix = "Use one of the options listed below."});
        if (i + 1 >= argc)
            return usage_error({.problem = option + " needs a value",
                                .fix = "Write the value after it, such as " + option +
                                       (named  ? " \"Room\""
                                        : slot ? " A=room.wav"
                                        : rate ? " 48000"
                                               : " 2") +
                                       "."});
        if (slot) {
            const std::basic_string_view given(argv[++i]);
            const auto letter = given.empty() ? 0U : static_cast<std::uint32_t>(given[0]) - 'A';
            if (given.size() < 3 || given[1] != '=' || letter >= convolver::max_bank_slots)
                return usage_error({.problem = "--slot needs a letter from A to H and a file",
                                    .fix = "Write both with = between them, such as --slot "
                                           "A=room.wav."});
            if (std::ranges::find(slots, letter, &Slot::letter) != slots.end())
                return usage_error({.problem = "two --slot options have the same letter",
                                    .fix = "Give each filter its own letter from A to H."});
            slots.push_back({letter, fs::path(given.substr(2))});
            continue;
        }
        auto value_text = ascii(argv[++i]);
        if (named) {
            try {
                name = utf8_string(fs::path(argv[i]));
            } catch (const std::exception&) { // Windows: unpaired UTF-16 surrogates
                name.clear();
            }
            if (name.empty())
                return usage_error({.problem = "--name needs a name in Unicode text",
                                    .fix = "Write the preset's name after --name."});
            continue;
        }
        const auto limit = static_cast<unsigned long>(rate ? std::size_t{convolver::max_sample_rate}
                                                           : convolver::max_channel_count);
        unsigned long value = 0;
        if (!positive(value_text, limit, value))
            return usage_error({.problem = option + " " + value_text +
                                           " is not a whole number from 1 to " +
                                           std::to_string(limit),
                                .fix = "Write a whole number in that range, such as " + option +
                                       (rate ? " 48000" : " 2") + "."});
        if (rate)
            chosen.selection.sample_rate = static_cast<int>(value);
        else if (option == "--input-channels")
            chosen.selection.input_channels = value;
        else
            chosen.selection.output_channels = value;
        chosen.selected = true;
    }
    if (chosen.whole_list && chosen.selected)
        return usage_error(
            {.problem = "--whole-list cannot be used with --sample-rate, --input-channels or "
                        "--output-channels",
             .cause = "Those options choose one entry of the list.",
             .fix = "Leave them out to keep the whole list, or leave out --whole-list to keep the "
                    "entry they choose."});
    if (bank ? slots.size() != 2 : !slots.empty())
        return usage_error(
            {.problem = bank ? "--bank needs two --slot options" : "--slot needs --bank",
             .fix = "Give the two filters to compare, such as --bank --slot A=reference.cfg "
                    "--slot B=corrected.cfg comparison.vstpreset."});
    const std::size_t first = bank ? 0 : 1;
    if (positional.size() <= first) {
        std::cerr << usage;
        return 2;
    }
    std::vector<fs::path> outputs;
    for (std::size_t k = first; k < positional.size(); ++k)
        outputs.emplace_back(argv[positional[k]]);
    return make_presets(bank ? fs::path() : fs::path(argv[positional.front()]), slots, outputs,
                        chosen, name);
}
