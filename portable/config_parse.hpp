// SPDX-License-Identifier: GPL-2.0-or-later
// Private: legacy configuration text parsing and list/asset resolution, shared by
// the loader (config.cpp) and inspection (inspection.cpp). Not installed.
#pragma once
#include "advice.hpp"
#include "convolver/io.hpp"
#include "sound_files.hpp"
#include "utf8.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace convolver {
struct InspectionOptions;
struct InspectionReport;
} // namespace convolver

namespace convolver::detail {
// Limits shared by loading, inspection and tests.
inline constexpr std::size_t max_text_bytes = 1024 * 1024;
inline constexpr std::size_t max_decoded_samples = 64 * 1024 * 1024;
inline constexpr std::size_t max_delay_frames = 16 * 1024 * 1024;
inline constexpr std::size_t max_list_depth = 16;
inline constexpr std::size_t max_list_visits = 4096;
inline constexpr std::size_t max_filter_paths = 4096;
inline constexpr std::size_t max_routes = 4096;
// Configuration/list text read by one resolution; a shared sublist counts each read.
inline constexpr std::size_t max_total_text_bytes = 16 * 1024 * 1024;
// One --all-configurations inspection (ROBUST-2): IR samples decoded by all the
// entries it verifies (16 renders' worth), and the filter paths and routes it
// reports. A path can have thousands of routes, so routes count on their own.
inline constexpr std::size_t max_inspected_samples = 16 * max_decoded_samples;
inline constexpr std::size_t max_inspected_paths = 4 * max_filter_paths;
inline constexpr std::size_t max_inspected_routes = 32 * max_routes;

// Physical 1-based line and byte column (a UTF-8 BOM is not counted). Zero means
// the location is unknown or the whole file.
struct SourceLocation {
    std::filesystem::path file;
    std::size_t line = 0, column = 0;
};
// One list entry that led to a nested file, outermost first.
using IncludeChain = std::vector<SourceLocation>;

// Expected configuration failures. what() is "FILE:LINE:COLUMN: PROBLEM" plus
// "; included from LIST:LINE" for each enclosing list, innermost first, then
// the reason's Cause, Fix and Note lines (portable/advice.hpp); advice() is
// the same message in its parts (PLUG-39 step 5b), the location and lists
// in its problem.
class ConfigurationError : public std::runtime_error, public Advised {
  public:
    ConfigurationError(std::string code, SourceLocation, Advice reason);
    const char* what() const noexcept override;
    const std::string& code() const noexcept {
        return code_;
    }
    const SourceLocation& location() const noexcept {
        return location_;
    }
    // The reason without the location, as text (advice_text()).
    std::string reason() const {
        return advice_text(reason_);
    }
    // Outermost first.
    const IncludeChain& include_chain() const noexcept {
        return chain_;
    }
    void included_from(SourceLocation);

  private:
    void format();
    std::string code_;
    SourceLocation location_;
    Advice reason_;
    IncludeChain chain_;
    std::string message_;
};

struct ParsedReference {
    std::string spelling; // As written, after comment removal and trimming.
    SourceLocation location;
};
struct ParsedRoute {
    std::string token;
    std::size_t column = 0;
    std::size_t channel = 0;
    float gain = 1; // Effective: -0 becomes channel 0 with gain -1.
};
struct ParsedDelay {
    std::string token;
    std::size_t column = 0;
    float milliseconds = 0;
    std::size_t frames = 0; // Truncated, as rendering uses.
};
struct ParsedPath {
    ParsedReference ir;
    std::string channel_token;
    SourceLocation channel_location;
    std::size_t ir_channel = 0;
    std::vector<ParsedRoute> inputs, outputs;
    std::size_t input_line = 0, output_line = 0;
};
struct ParsedConfiguration {
    std::vector<std::string> header_tokens;
    std::size_t header_line = 0;
    int sample_rate = 0;
    std::size_t input_channels = 0, output_channels = 0;
    std::uint32_t channel_mask = 0;
    std::vector<ParsedDelay> input_delays, output_delays;
    std::size_t input_delay_line = 0, output_delay_line = 0;
    std::vector<ParsedPath> paths;
};
struct ParsedDocument {
    enum class Kind { configuration, list };
    Kind kind = Kind::configuration;
    std::filesystem::path source;
    ParsedConfiguration configuration;    // Kind::configuration only.
    std::vector<ParsedReference> entries; // Kind::list only.
};

// Parse bounded configuration or list text. No filesystem or decoder access.
// Throws ConfigurationError with the physical location of the first problem.
ParsedDocument parse_configuration_text(std::string_view text, const std::filesystem::path& source);
// Whether text cannot be a configuration: longer than max_text_bytes, or
// holding a byte no configuration holds (NUL or another control character
// but tab, CR and LF). parse_configuration_text() refuses such text.
bool not_configuration_text(std::string_view text) noexcept;
// Read at most max_text_bytes + 1 bytes, so a longer file is seen to be too
// large; throws ConfigurationError if unreadable. PERF-46: `stop_at_binary`
// stops after the first piece (64 KiB) holding a byte no configuration has,
// for a caller that only needs not_configuration_text() to be true then.
std::string read_configuration_text(const std::filesystem::path&, bool stop_at_binary = false);

// How a reference spelled in owner resolves on this platform, without opening it.
// Throws ConfigurationError (code "nonportable-path") for Windows drive, UNC and
// rooted references on non-Windows platforms; the reason names any existing
// relative replacement beside the owner. A reference that is not UTF-8 text
// (CFG-3) throws "not-utf8" on Windows, where no file can have that name; on
// macOS and Linux it resolves as its bytes, and the caller reports it as
// "not-utf8" only when no file has that name.
// file_exists replaces the filesystem check used for that suggestion.
using FileExists = std::function<bool(const std::filesystem::path&)>;
std::filesystem::path resolve_reference(const std::filesystem::path& owner, const ParsedReference&,
                                        const FileExists& = {});

// Header, delays and routes without coefficients.
Configuration configuration_graph(const ParsedConfiguration&);
// Zero expected values are unspecified and match anything.
bool matches(int sample_rate, std::size_t input_channels, std::size_t output_channels,
             const ConfigurationSelection&);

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
std::optional<FilterLayout> default_layout(bool sound_file, std::size_t inputs, std::size_t outputs,
                                           std::size_t wanted_inputs,
                                           std::size_t wanted_outputs) noexcept;
// The one decision, for loading, --inspect and the advice when nothing fits
// (jrp's review of 547e2dd, §2), of how a default routing plays a candidate
// with `rate`, `inputs` and `outputs` for the wanted rate (0: any) and
// channels: default_layout(), or nothing when the rate differs or when a
// four-channel IR file whose header marks it as Ambisonics B-format
// (`ambisonic`) would otherwise play as true stereo (EDGE-3).
std::optional<FilterLayout> candidate_layout(bool sound_file, bool ambisonic, int rate,
                                             std::size_t inputs, std::size_t outputs,
                                             int wanted_rate, std::size_t wanted_inputs,
                                             std::size_t wanted_outputs) noexcept;
// Whether the B-format marking is what keeps such a file from playing as
// true stereo, so the advice names B-format only there.
bool b_format_refused(bool sound_file, bool ambisonic, std::size_t inputs, std::size_t outputs,
                      std::size_t wanted_inputs, std::size_t wanted_outputs) noexcept;
// The configuration as `layout` plays it on `channels` channels: each_channel
// repeats a one-input, one-output configuration's paths and delays for each
// channel; true_stereo routes the four paths of a four-channel IR file read
// as it is (one per channel) as left to left, left to right, right to left
// and right to right. as_is returns it unchanged. Not for the audio thread.
Configuration laid_out(Configuration, FilterLayout, std::size_t channels);

// A filter considered during selection, for explaining why none matched.
struct SelectionCandidate {
    std::filesystem::path path;
    bool sound_file = false;
    int sample_rate = 0;
    std::size_t input_channels = 0, output_channels = 0;
    // EDGE-3: a four-channel WAV whose header marks it as Ambisonics B-format,
    // which is never taken for true stereo (HeaderInspection::ambisonic).
    bool ambisonic = false;
};
// First take an exact match. A single file can also use its default layout
// immediately; only the loader may accept fewer inputs for a wider host bus.
std::optional<FilterLayout> selection_layout(const SelectionCandidate&,
                                             const ConfigurationSelection&, bool defaults,
                                             bool root, bool fewer_inputs = false);
// Revisit a list for default routing only if the first traversal found no
// match and saw a candidate that could fit. Each traversal has its own
// resolver, budgets and source paths.
bool select_entries(const std::vector<SelectionCandidate>&, const ConfigurationSelection&,
                    bool allow_defaults, const std::function<bool(bool defaults)>& visit);
// A self-contained explanation of why no candidate matches `wanted`, naming each
// difference and what to change. `subject` says where the wanted properties came
// from, for example "the input audio". `list` is true when `filter` is a list.
// `who` chose `wanted`, which decides the advice: the audio to be filtered
// (the CLI: convert the audio), a plug-in host (the host's settings and
// loading the file in Convolver, not command-line options), or options alone
// (convolver-preset: choose other values; also a tool such as
// convolver-equalizer-apo with no --raw-filter-format, for a raw filter's
// advice).
enum class Chooser { audio, host, options };
Advice explain_no_match(const std::filesystem::path& filter, bool list,
                        const std::vector<SelectionCandidate>& candidates,
                        const ConfigurationSelection& wanted, std::string_view subject,
                        Chooser who = Chooser::audio);
// What load_configuration() throws when no filter in the file matches the
// selection: the explanation, and what it was worked out from, so a plug-in
// can say which rate or channels the file was made for.
struct NoMatch : std::runtime_error, Advised {
    NoMatch(Advice explanation, bool in_list, std::vector<SelectionCandidate> checked)
        : std::runtime_error(advice_text(explanation)), Advised(std::move(explanation)),
          list(in_list),
          candidates(std::make_shared<const std::vector<SelectionCandidate>>(std::move(checked))) {}
    bool list = false; // The file is a configuration list.
    std::shared_ptr<const std::vector<SelectionCandidate>> candidates; // In entry order.
};

struct DecodedIr {
    std::filesystem::path resolved;
    AudioInfo info{};
    std::size_t frames = 0;
    std::optional<RawEncoding> raw; // Present when read as a headerless raw filter.
};
// Whether a filter's name ends in .pcm or .raw (any case). Looks at the name only.
bool raw_filter_name(const std::filesystem::path&);
// A filter with such a name is a headerless mono file at the configuration's
// sample rate (little-endian float32 by default, as DRC and BruteFIR write
// them), unless the reader recognises its content as a sound file
// (sound_file_header: a WAV or AU named .pcm still reads through its header).
// Opens regular files to decide; a missing file or a named pipe counts as raw.
bool raw_filter(const std::filesystem::path& resolved, const SoundFiles&);
// Decode every path's selected IR channel into cfg (from configuration_graph).
// Each file is opened and decoded once, however many paths name it (PERF-6).
// budget counts decoded samples across one resolution operation, charging
// every path as if its file were decoded for it alone. `who`: whose words a
// raw filter's message uses; only Chooser::audio (`convolver`) names
// --raw-filter-format (DIAG-25).
std::vector<DecodedIr> decode_impulses(const ParsedDocument&, Configuration& cfg,
                                       std::size_t& budget, const SoundFiles&,
                                       RawEncoding raw_encoding = {}, Chooser who = Chooser::audio);
// A sound file used directly: diagonal routing, decoded coefficients.
Configuration decode_audio_filter(SoundFile&, std::size_t& budget, const SourceLocation&);

// DIAG-6: the reader's reason for refusing a file that starts with a sound
// file container's marker (header_marker()).
struct RefusedSoundFile : std::runtime_error, Advised {
    explicit RefusedSoundFile(Advice reason)
        : std::runtime_error(advice_text(reason)), Advised(std::move(reason)) {}
};
// DIAG-6: the error for a sound file at `path` that the reader refused with
// `reason`, code unreadable-asset. The location already names the file, so
// the copy of its path in the reader's problem is left out.
ConfigurationError refused_sound_file(const std::filesystem::path& path, Advice reason);
// Walks a configuration, sound file or (nested) list in entry order, with the
// historical limits and cycle detection, and hands each leaf to a visitor.
class Resolver {
  public:
    struct Leaf {
        const std::filesystem::path& path;
        const IncludeChain& chain;
        const ParsedDocument* document; // Null for a sound file.
        SoundFile* audio;               // Null for configuration text.
        // PERF-46: for a configuration, a visitor that chooses it (or checks
        // it) calls this before decoding its IRs, so one that cannot be
        // resolved is reported, at its line, as it always was; for one
        // passed over, nothing is. Called after the visitor returns true
        // if it did not call it.
        const std::function<void()>* choose = nullptr;
        SelectionCandidate candidate(const ConfigurationSelection&) const;
    };
    // Return true to stop traversal (first match found).
    using Visitor = std::function<bool(const Leaf&)>;
    // Called for a failed entry when set; return true to continue with siblings.
    using ErrorHandler = std::function<bool(const ConfigurationError&)>;
    // Lists, before their entries are visited.
    using ListObserver = std::function<void(const ParsedDocument&, const IncludeChain&)>;

    // Replaceable file access, for bounded in-memory fuzzing. open_audio is
    // required: it returns null for a file that is not a sound file (from()
    // makes one for a reader). It may instead throw RefusedSoundFile for a
    // file that starts like a sound file but that the reader refused; the
    // file is then read as text, and if it cannot be a configuration the
    // reader's reason is reported. Other empty members use the filesystem
    // and read_configuration_text.
    struct Sources {
        std::function<std::unique_ptr<SoundFile>(const std::filesystem::path&)> open_audio;
        std::function<std::string(const std::filesystem::path&)> read_text;
        std::function<std::filesystem::path(const std::filesystem::path&)> canonical;
        FileExists exists;
    };
    // Files read with `reader`, otherwise from the filesystem.
    static Sources from(const SoundFiles& reader);
    explicit Resolver(Visitor, ErrorHandler, ListObserver, Sources);
    // Returns true if the visitor stopped traversal.
    bool run(const std::filesystem::path&);
    // Every configuration, list and referenced IR visited, canonical, in order.
    // PERF-46: the IRs of configurations the visitor passed over are made
    // canonical here, when asked for; one that cannot be is kept as named.
    const std::vector<std::filesystem::path>& sources();
    // What the leaf the visitor chose was read from, canonical, in order:
    // each list and configuration visited up to it, then its own IRs, but not
    // the IRs of entries it passed over, which need not be installed
    // (VST3-11: the files a window watches). Empty until a visitor chooses.
    const std::vector<std::filesystem::path>& chosen_sources() const noexcept {
        return chosen_sources_;
    }

  private:
    bool visit(const std::filesystem::path&);
    std::filesystem::path canonical(const std::filesystem::path&, const SourceLocation&);
    std::filesystem::path canonical_or_named(const std::filesystem::path&);
    Visitor visitor_;
    ErrorHandler on_error_;
    ListObserver on_list_;
    Sources files_;
    std::size_t text_bytes_ = 0;
    std::set<std::filesystem::path> active_;
    std::vector<std::filesystem::path> sources_;
    // PERF-46: entries of sources_ still as their configuration named them.
    std::vector<std::size_t> unresolved_;
    // PERF-46: each path made canonical once, however often it is named.
    std::map<std::filesystem::path, std::filesystem::path> canonical_paths_;
    std::vector<std::filesystem::path> chosen_sources_;
    IncludeChain chain_;
    std::size_t visits_ = 0;
};

// inspect_configuration() with other --all-configurations limits, so tests can
// reach them without decoding a gibibyte of samples.
struct InspectionLimits {
    std::size_t samples = max_inspected_samples;
    std::size_t paths = max_inspected_paths;
    std::size_t routes = max_inspected_routes;
};
// PERF-45: `decoded`, when given, receives each reported configuration's
// filter as it was verified (the layout applied), or nothing where it was
// not, so a caller need not decode the IRs again. A report that is not valid
// keeps none, so a list that will be refused never holds every entry's
// filters at once. `who`: whose words a raw filter's advice uses, as for
// decode_impulses() (DIAG-25: the exporter has no --raw-filter-format).
InspectionReport inspect_configuration(const std::filesystem::path&, const InspectionOptions&,
                                       InspectionLimits,
                                       std::vector<std::optional<Configuration>>* decoded = nullptr,
                                       Chooser who = Chooser::audio);
} // namespace convolver::detail
