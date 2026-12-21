// SPDX-License-Identifier: GPL-2.0-or-later
// Private: how the configuration loader opens filter files. The loader itself
// (config.cpp) links no sound-file library: the tools and the LV2 plug-in hand
// it libsndfile (io.cpp), and the Audio Unit hands it macOS's own AudioToolbox
// (audio_toolbox.cpp), so the component needs nothing beyond macOS. Not installed.
#pragma once
#include "convolver/advice.hpp"
#include "convolver/io.hpp"
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace convolver::detail {
enum class FilterLayout; // config_parse.hpp
// ROBUST-21: a frame count a file declares, as std::size_t; the largest
// size_t for one a 32-bit build cannot hold, so the limit on decoded samples
// still refuses the file before anything is read or reserved.
constexpr std::size_t declared_count(std::uint64_t frames) noexcept {
    return frames > SIZE_MAX ? SIZE_MAX : static_cast<std::size_t>(frames);
}
// One open filter file, read once from the start.
class SoundFile {
  public:
    virtual ~SoundFile() = default;
    virtual AudioInfo info() const noexcept = 0;
    // The frame count the file declares, when it declares one.
    virtual std::optional<std::size_t> declared_frames() const noexcept = 0;
    // EDGE-16: whether the header marks the file as Ambisonics B-format
    // (HeaderInspection::ambisonic), read once when the file is opened.
    virtual bool ambisonic() const noexcept = 0;
    // Fills whole frames, interleaved; returns the frames read, zero at the end.
    // Throws std::runtime_error on a read failure or a nonfinite sample.
    virtual std::size_t read(std::span<float> interleaved) = 0;
    virtual void close() = 0;
};
// A sound-file reader. Every member throws std::runtime_error (or
// std::invalid_argument for a bad caller argument) saying why a file cannot
// be read.
struct SoundFiles {
    // A file read through its own header.
    std::unique_ptr<SoundFile> (*open)(const std::filesystem::path&);
    // A headerless file of `spec` channels at its rate, stored as `encoding`.
    std::unique_ptr<SoundFile> (*open_raw)(const std::filesystem::path&, RawSpec spec,
                                           RawEncoding encoding);
    // Whether the content is a sound file, as sound_file_header() decides for
    // libsndfile: a .pcm or .raw filter is headerless unless this is true.
    bool (*recognised)(const std::filesystem::path&);
    // Optional observation of each resolved source before it is read.
    // Only a window load records stamps for Auto-Reload.
    std::function<void(const std::filesystem::path&)> before_read{};
    // PERF-75: avoid an expensive audio format search on text documents.
    bool probe_text_first = false;
};
// libsndfile, as the command line reads files (io.cpp, in Convolver::io).
const SoundFiles& libsndfile_files();
#ifdef __APPLE__
// macOS's AudioToolbox (audio_toolbox.cpp, in convolver_audio_toolbox).
const SoundFiles& audio_toolbox_files();
#endif

// What load_configuration() reports and how it explains and chooses, beyond
// the selection (API-4). Every member is optional: the default reports
// nothing and chooses as the command line does.
struct LoadOptions {
    // Receives every file the filter names, as the public
    // load_configuration()'s `source_paths`.
    std::vector<std::filesystem::path>* source_paths = nullptr;
    // Receives the selected filter's headerless raw IR files.
    std::vector<std::filesystem::path>* raw_filters = nullptr;
    // What the selected filter was read from (Resolver::chosen_sources()):
    // unlike `source_paths`, not the IRs of list entries passed over.
    std::vector<std::filesystem::path>* chosen_paths = nullptr;
    // The routing the result was laid out with (EDGE-3, default_layout()):
    // as_is for an exact match. A plug-in or preset keeps a one-channel
    // filter as it is, and chosen_layout still says each_channel.
    FilterLayout* chosen_layout = nullptr;
    // The selection is a plug-in host's, so a mismatch is explained in its
    // terms (explain_no_match()).
    bool plugin = false;
    // The selection comes from command-line options alone, with no audio
    // (convolver-preset), so the advice is to choose other values.
    bool from_options = false;
    // False takes only an exact match from a list's entries, so a plug-in
    // can try PLUG-33's fewer inputs before the default routings
    // (read_filter_file()); a file that is not a list is still taken by a
    // default routing, in the same read (PERF-63), and its refusal is the
    // same either way.
    bool default_layouts = true;
    // Also takes a file that is not a list, at the selection's rate, with
    // its outputs and fewer inputs (PLUG-33), where nothing else fits, so it
    // is read once.
    bool fewer_inputs = false;
};
// load_configuration(), reading filter files with `files`.
Configuration load_configuration(const std::filesystem::path&, const ConfigurationSelection&,
                                 const SoundFiles& files, const LoadOptions& = {});

// EDGE-1: what a plug-in keeps of a configuration list: each entry that a
// host at some rate the list names, with 1 to `channels` inputs and outputs,
// would play (pick_entry()), in list order, each read as it is (a sound file
// one path per channel, never laid out). Every entry the list names is
// checked as a host start would read it (the lists, the configurations'
// text and the sound files' headers, so a missing or damaged one refuses the
// whole list); only the entries kept are decoded, so an entry no host would
// play may name IRs that are missing (PERF-46). `sources` receives every
// file visited, as load_configuration()'s `source_paths`. Throws as
// load_configuration() does, and NoMatch (with every entry) when no entry
// plays at any rate with 1 to `channels` inputs and outputs.
struct ImportedEntry {
    std::filesystem::path path; // As the list names it, joined to its folder.
    std::uint32_t position = 0; // HostListEntry::position.
    bool sound_file = false, ambisonic = false;
    Configuration filter;
};
std::vector<ImportedEntry>
import_configuration_list(const std::filesystem::path&, const SoundFiles& files,
                          std::size_t channels,
                          std::vector<std::filesystem::path>* sources = nullptr);

// Shared by the readers.
// What the first bytes of a file say about it: a container marker no sample
// data can be mistaken for (RIFF, RIFX, RF64, BW64, riff, FORM, caff, fLaC,
// OggS, .snd, dns.), a pattern sample data often matches (a bare MPEG frame
// sync, an Akai MPC 2000 marker), or neither. Only regular files are opened.
enum class HeaderMarker { container, sample_like, none };
HeaderMarker header_marker(const std::filesystem::path&);
// IO-11: the sizes a WAV's header should have given, for a file whose writer
// never filled them in (FFmpeg writing to a pipe leaves 0xFFFFFFFF).
struct WaveSizes {
    std::uint32_t riff_size = 0;    // The file's length less 8, at offset 4.
    std::uint64_t data_size_at = 0; // Where the 'data' size is; 0 if it was given.
    std::uint32_t data_size = 0;    // The audio's length in bytes, to go there.
};
// Writes those sizes over the unfilled ones in `bytes`, which were read from
// the file at offset `position`: the file as its header should have been.
// libsndfile reads such a file to its end unaided; AudioToolbox reads it
// short unless it is shown the sizes (audio_toolbox.cpp).
void fill_in_sizes(const WaveSizes&, std::uint64_t position,
                   std::span<unsigned char> bytes) noexcept;
// IO-12: samples stored as plain numbers, `frames` frames of info.channels
// samples each in `encoding`, from byte `offset` of a file. `ambisonic`:
// the header marks them as B-format (SoundFile::ambisonic()).
struct StoredSamples {
    AudioInfo info;
    RawEncoding encoding;
    std::uint64_t offset = 0;
    std::uint64_t frames = 0;
    bool ambisonic = false;
};
// PERF-40: what a file's header says, read with one open and one walk over
// its chunks. Each reader inspects a file once, as it opens it; libsndfile or
// AudioToolbox then opens it a second time to decode it. Only regular files
// are opened; anything else, or a file that cannot be read, gives the
// defaults, and its reader explains why it cannot be read.
struct HeaderInspection {
    // What its first bytes say (header_marker()).
    HeaderMarker marker = HeaderMarker::none;
    // The sizes a WAV whose header never got them should have had, as
    // fill_in_sizes() writes them; such a file is read to its end.
    std::optional<WaveSizes> unsized;
    // IO-12: libsndfile 1.2.2 decodes every subtype of a Wave64 file with
    // WAVE_FORMAT_EXTENSIBLE as integer PCM, so 32-bit float 1.0 reads as
    // 0.496, A-law and µ-law come out as noise, and 64-bit float does not
    // open. For a Wave64 file whose extensible subtype is 32- or 64-bit float
    // (FFmpeg writes pcm_f32le and pcm_f64le so): where its samples are, for
    // open_stored_samples(); both readers decode them so.
    std::optional<StoredSamples> stored;
    // EDGE-3: whether its format chunk marks it as Ambisonics B-format (the
    // extensible format's B-format subtypes, as .amb files carry), which is
    // never played as true stereo. EDGE-16: in a WAV, RF64, BW64 or Wave64
    // file, wherever the chunk is among the others (SoundFile::ambisonic()).
    bool ambisonic = false;
    // Why the reader must refuse the file, an AdvisedError naming it: a
    // RIFF/WAVE file whose chunks or data are truncated, which libsndfile
    // would accept with fewer frames, or a Wave64 file with an extensible
    // subtype that is neither PCM nor such float. Other files pass unchecked.
    std::exception_ptr refusal;
    // Throws the refusal, if there is one.
    void check() const {
        if (refusal)
            std::rethrow_exception(refusal);
    }
};
HeaderInspection inspect_header(const std::filesystem::path&);
// The inspection's refusal, thrown, or else its unsized sizes.
std::optional<WaveSizes> validate_wave(const std::filesystem::path&);
// The inspection's B-format marking; false for a file that cannot be read.
bool ambisonic_b_format(const std::filesystem::path&) noexcept;
// The WAVE_FORMAT_EXTENSIBLE fields a RIFF/WAVE, RF64 or BW64 file's first
// format chunk declares, if it has them, found by the same walk over its
// chunks: for the writer, which checks what libsndfile wrote.
struct ExtensibleFields {
    std::uint16_t valid_bits = 0;
    std::uint32_t channel_mask = 0;
    std::uint64_t valid_bits_offset = 0; // File offset of wValidBitsPerSample.
};
std::optional<ExtensibleFields> declared_extensible(const std::filesystem::path&);
// The rate and channel limits every reader applies (1 to max_sample_rate Hz,
// 1 to max_channel_count channels); throws std::invalid_argument, for values
// a caller gave.
void validate_audio_info(AudioInfo);
// The same for what a file's own header says, a data error: throws
// std::runtime_error naming the file, advised as unsupported_rate() or for
// its channels.
void validate_file_info(const std::filesystem::path&, AudioInfo);
// DIAG-29: a sound file whose header gives a sample rate outside 1 to
// max_sample_rate Hz, or one that is not a whole number of hertz.
Advice unsupported_rate(const std::filesystem::path&, double rate);
// DIAG-29: why a reader could not open a sound file, for open_refusal().
enum class OpenRefusal {
    missing,  // The path leads to no file that may be read: decided from the path.
    access,   // The file is there, but the system did not let this program read it.
    damaged,  // Damaged, incomplete, or not a sound file.
    encoding, // A kind of file the reader knows, with an encoding it does not.
    other,    // The system failed some other way.
};
// The message for a sound file that would not open: "cannot open sound file
// <path>", then the cause, which ends with `reason` in parentheses when
// there is one (the system's words, or its code), and the fix. `hint`, a
// sentence, is the note for a refusal a sandboxed host can be the reason
// for (missing and access).
Advice open_refusal(const std::filesystem::path&, OpenRefusal, std::string_view reason = {},
                    std::string_view hint = {});
// DIAG-29: a file ("-": standard input) that failed while it was being
// read, after it opened, or (`closing`) as it was closed; `reason` is the
// system's or the library's words.
Advice read_failure(const std::filesystem::path&, std::string_view reason, bool closing = false);
// " (reason)" without its closing full stop, for a Cause; empty for none.
std::string system_words(std::string_view reason);
// Reads `samples` from `path` itself, needing no sound-file library: the
// headerless files of the AudioToolbox reader, and the stored samples
// inspect_header() finds, on both readers. `headerless` says the samples were read as the type
// a .cfg gave (invalid_sample_message()); `hint` is open_refusal()'s, for a
// file that cannot be opened. Throws std::runtime_error for a rate or
// channel count out of range (validate_file_info()).
std::unique_ptr<SoundFile> open_stored_samples(const std::filesystem::path&,
                                               const StoredSamples& samples, bool headerless,
                                               std::string_view hint = {});
// DIAG-1: what to do about a sound file that cannot be read because of its
// content, added to the reason by both readers.
inline constexpr std::string_view damaged_file_advice =
    "the file is damaged or incomplete, or is not a sound file; export it again from the "
    "program that made it";
// A headerless file or stream whose length is not a whole number of frames.
inline Advice raw_incomplete_frame() {
    return {
        .problem = "RAW input ends with an incomplete frame",
        .cause = "Its length is not a whole number of frames.",
        .fix =
            "Check the channel count and sample type given for it, or whether it was cut short."};
}
// Where a sample is, for messages: "at 0.100 s (frame 4800), channel 2".
// Frames count from 0 and channels from 1.
std::string sample_position(std::uint64_t frame, std::size_t channel, int sample_rate);
// The message for a NaN or infinite sample read from `path` ("-": standard
// input). `raw`: the file has no header and was read as this sample type, so
// the type is the likelier cause than damage.
Advice invalid_sample_message(const std::filesystem::path& path, std::uint64_t frame,
                              std::size_t channel, int sample_rate,
                              std::optional<RawEncoding> raw = std::nullopt);
// Bytes per raw sample; throws std::invalid_argument for pcm8.
std::size_t raw_sample_bytes(SampleType);
// One raw sample as float. `width` must be raw_sample_bytes(e.sample), which
// the readers validate and keep (IO-14); a width of 0 or more than 8 decodes
// as NaN, which the readers refuse. Integers are scaled by 2^-(bits-1), as
// libsndfile does.
float decode_raw(const std::byte*, RawEncoding, std::size_t width) noexcept;
// PERF-42: `count` samples from `p` into `out`, each exactly as decode_raw()
// decodes it, a block at a time (native-order 32-bit float is copied).
void decode_raw_samples(const std::byte* p, std::size_t count, RawEncoding, std::size_t width,
                        float* out) noexcept;
} // namespace convolver::detail
