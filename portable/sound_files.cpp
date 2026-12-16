// SPDX-License-Identifier: GPL-2.0-or-later
// The parts of reading filter files that need no sound-file library, shared by
// the libsndfile reader (io.cpp) and the AudioToolbox reader (audio_toolbox.cpp).
#include "sound_files.hpp"
#include "advice.hpp"
#include "bytes.hpp"
#include "convolver/engine.hpp"
#include "decimal_text.hpp"
#include "denormals.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <fstream>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace convolver {
namespace detail {
namespace {
// What a file's first bytes say (header_marker()).
HeaderMarker marker_of(std::span<const unsigned char> head) {
    if (head.size() >= 4) {
        // These container markers are unmistakable, and libsndfile does not
        // always say it saw them: it does not know BW64, and it reports an AU
        // or WAV in an encoding it lacks as unrecognised.
        const std::string_view marker(reinterpret_cast<const char*>(head.data()), 4);
        for (const std::string_view known : {"RIFF", "RIFX", "RF64", "BW64", "riff", "FORM", "caff",
                                             "fLaC", "OggS", ".snd", "dns."})
            if (marker == known)
                return HeaderMarker::container;
    }
    // libsndfile identifies two formats from too few bits for sample data not
    // to match by chance: a bare MPEG frame sync (11 bits, about one file in
    // 5000; its source calls the check "prone to false positives") and an Akai
    // MPC 2000 sample (two bytes, 01 04). Neither is a format anyone names
    // .pcm or .raw. An MPEG file with an ID3v2 tag still counts: libsndfile
    // identifies it from the tag.
    if (head.size() >= 2 &&
        ((head[0] == 0xFF && (head[1] & 0xE0) == 0xE0) || (head[0] == 1 && head[1] == 4)))
        return HeaderMarker::sample_like;
    return HeaderMarker::none;
}
} // namespace
HeaderMarker header_marker(const std::filesystem::path& path) {
    // Opening anything but a regular file could block (a named pipe) or
    // consume data that cannot be read again.
    std::error_code ec;
    if (path == "-" || !std::filesystem::is_regular_file(path, ec))
        return HeaderMarker::none;
    std::array<unsigned char, 4> head{};
    std::ifstream file(path, std::ios::binary);
    file.read(reinterpret_cast<char*>(head.data()), head.size());
    return marker_of(std::span(head).first(static_cast<std::size_t>(file.gcount())));
}
namespace {
// A size a writer leaves when it cannot go back to fill in the real one:
// FFmpeg writes it in the RIFF header and in 'data' first, and replaces it
// only when it finishes writing to a file it can seek in.
constexpr std::uint32_t unknown_size = 0xffffffff;
// A WAV without sizes that is refused all the same, with its own advice.
struct UnsizedRefusal : std::runtime_error {
    UnsizedRefusal(const char* what, const char* cause_text, const char* fix_text)
        : std::runtime_error(what), cause(cause_text), fix(fix_text) {}
    const char* cause;
    const char* fix;
};
// As many chunks as a RIFF WAV may have; one with more is refused.
constexpr int most_chunks = 65536;

// The first format chunk of a RIFF, RF64 or BW64 file: up to its first 40
// bytes, its length, and where its contents start.
struct FormatChunk {
    std::array<unsigned char, 40> bytes{};
    std::uint64_t length = 0, read = 0, at = 0;
};
// What walk_riff() found.
struct RiffWalk {
    std::optional<FormatChunk> format;
    std::optional<WaveSizes> unsized;
};
// PERF-40: the one walk over a RIFF-family file's chunks, from `file`
// already open, for every reader and for the writer's own check. RIFF, RF64
// and BW64 share their chunk layout; in the last two, a size of 0xffffffff
// (the audio's, in practice) is given in the 'ds64' chunk.
//
// `strict`: a RIFF/WAVE file's layout is checked to its end, and a fault
// throws. libsndfile takes a WAV that ends early for a shorter one, so the
// chunk layout is checked here first. IO-10: two layouts that break the
// format's rules are accepted, because libsndfile and FFmpeg read them and
// common writers produce them; macOS's AudioToolbox reads the first, and the
// second once it is shown the sizes. Both rules are narrow on purpose; every
// other mismatch is still refused.
// - No pad byte after the last chunk: a chunk of odd length ending exactly
//   where the RIFF size ends (Python's wave module writes mono 24-bit audio
//   with an odd number of frames so). A RIFF size that counts the pad byte
//   in a file that lacks it is a file cut short, and is refused.
// - Sizes never filled in (IO-11, jrp's decision of 10 November 2026): a
//   RIFF size of unknown_size that the file is too short for means "to the
//   end of the file", and so does a 'data' size of unknown_size in such a
//   file. A writer stopped half way (FFmpeg killed while writing to a file)
//   leaves the same header, so that file is read as if it were whole; all
//   that can be checked is that PCM or float audio ends on a whole frame.
//   The sizes the header should have given are returned, because
//   AudioToolbox needs them (audio_toolbox.cpp). One such file is refused,
//   with its own advice: a file as long as the RIFF size says or longer,
//   4 GiB. There unknown_size is a size like any other, and libsndfile reads
//   the audio only as far as it reaches.
// Otherwise (RIFF, RF64 or BW64) the walk stops at the first format chunk,
// or quietly where the chunks stop making sense.
RiffWalk walk_riff(std::istream& file, std::uint64_t file_size, bool strict) {
    RiffWalk found;
    std::array<unsigned char, 40> bytes{};
    file.clear();
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), 12);
    if (file.gcount() != 12)
        return found;
    const auto form = std::string_view(reinterpret_cast<char*>(bytes.data()), 4);
    const bool sizes_in_ds64 = !strict && (form == "RF64" || form == "BW64");
    if ((form != "RIFF" && !sizes_in_ds64) ||
        std::string_view(reinterpret_cast<char*>(bytes.data() + 8), 4) != "WAVE")
        return found;
    const auto riff_size = detail::read_le32(std::as_bytes(std::span(bytes)).subspan(4));
    std::uint64_t end = file_size;
    bool unsized = false;
    WaveSizes sizes;
    if (strict) {
        end = std::uint64_t(riff_size) + 8;
        unsized = riff_size == unknown_size && end > file_size;
        if (unsized) {
            end = file_size;
            sizes.riff_size = static_cast<std::uint32_t>(end - 8);
        }
        if (end < 12 || end > file_size)
            throw std::runtime_error("truncated or invalid RIFF/WAVE size");
    }
    unsigned block_align = 0;
    bool pcm_or_float = false;
    std::vector<std::uint64_t> data_sizes;
    std::uint64_t ds64_data_size = unknown_size;
    std::uint64_t position = 12;
    int chunks = 0;
    while (position < end) {
        if (++chunks > most_chunks || end - position < 8) {
            if (strict)
                throw std::runtime_error("invalid RIFF/WAVE chunk layout");
            break;
        }
        file.seekg(static_cast<std::streamoff>(position));
        file.read(reinterpret_cast<char*>(bytes.data()), 8);
        if (!file) {
            if (strict)
                throw std::runtime_error("cannot read RIFF/WAVE chunk header");
            break;
        }
        std::uint64_t length = detail::read_le32(std::as_bytes(std::span(bytes)).subspan(4));
        // Copied: reading the format chunk below reuses the buffer.
        const auto tag = std::string(reinterpret_cast<char*>(bytes.data()), 4);
        const bool data = tag == "data", format_chunk = tag == "fmt ";
        if (sizes_in_ds64 && tag == "ds64" && length >= 16) {
            // The RIFF size, then the 'data' size, each 64 bits.
            file.read(reinterpret_cast<char*>(bytes.data()), 16);
            if (file.gcount() != 16)
                break;
            ds64_data_size = detail::read_le64(std::as_bytes(std::span(bytes)).subspan(8));
        } else if (sizes_in_ds64 && data && length == unknown_size) {
            length = ds64_data_size;
        }
        auto chunk_end = position + 8 + length + (length & 1u);
        if (strict) {
            if (unsized && data && length == unknown_size) {
                length = end - position - 8;
                chunk_end = end;
                sizes.data_size_at = position + 4;
                sizes.data_size = static_cast<std::uint32_t>(length);
            } else if ((length & 1u) && chunk_end == end + 1) {
                chunk_end = end; // The last chunk, without its pad byte.
            }
            if (!unsized && data && riff_size == unknown_size && length == unknown_size)
                throw UnsizedRefusal(
                    "the sizes in its WAV header were never filled in and the file is 4 GiB or "
                    "longer",
                    "The program that wrote it could not go back to the header: it wrote to a "
                    "pipe (as FFmpeg does with '-f wav -'), or it was stopped before it finished. "
                    "A WAV header cannot give a size of 4 GiB or more, so nothing says where the "
                    "audio ends.",
                    "Write the audio to a file in a format for long audio, such as RF64 or W64, "
                    "or send it as a RAW stream.");
            if (chunk_end > end)
                throw std::runtime_error("truncated RIFF/WAVE chunk");
            if (data)
                data_sizes.push_back(length);
        } else if (length > file_size && !format_chunk) {
            // A format chunk claiming more than the file is still read: its
            // first 40 bytes can mark B-format (PERF-40's review).
            break;
        }
        if (format_chunk) {
            if (strict && length < 16)
                throw std::runtime_error("invalid WAV format chunk");
            const auto wanted = std::min<std::uint64_t>(length, 40);
            file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(wanted));
            const auto read = static_cast<std::uint64_t>(file.gcount());
            if (!found.format)
                found.format = FormatChunk{bytes, length, read, position + 8};
            if (!strict)
                return found;
            if (read != wanted)
                throw std::runtime_error("cannot read WAV format");
            unsigned format = detail::read_le16(std::as_bytes(std::span(bytes)));
            if (format == 0xfffe && length >= 40)
                format = detail::read_le16(std::as_bytes(std::span(bytes)).subspan(24));
            pcm_or_float = format == 1 || format == 3;
            block_align = detail::read_le16(std::as_bytes(std::span(bytes)).subspan(12));
        }
        position = chunk_end;
    }
    if (pcm_or_float)
        for (const auto length : data_sizes)
            if (!block_align || length % block_align)
                throw std::runtime_error("WAV data ends with an incomplete frame");
    if (unsized)
        found.unsized = sizes;
    return found;
}

// What the subtype GUID of a WAVE_FORMAT_EXTENSIBLE format chunk (its first
// 40 bytes) names: its first field is the sample format (1 PCM, 3 IEEE
// float), and the rest is either the standard KSDATAFORMAT_SUBTYPE ending
// (00000000-0010-8000-00aa00389b71) or the Ambisonics B-format one
// (0721-11d3-8644-c8c1ca000000), or neither.
struct Subtype {
    std::uint32_t sample = 0;
    bool standard = false, b_format = false;
    bool known() const noexcept {
        return standard || b_format;
    }
};
Subtype extensible_subtype(const std::array<unsigned char, 40>& format) {
    constexpr std::array<unsigned char, 12> standard{0x00, 0x00, 0x10, 0x00, 0x80, 0x00,
                                                     0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71};
    constexpr std::array<unsigned char, 12> b_format{0x21, 0x07, 0xd3, 0x11, 0x86, 0x44,
                                                     0xc8, 0xc1, 0xca, 0x00, 0x00, 0x00};
    const auto tail = format.begin() + 28;
    return {detail::read_le32(std::as_bytes(std::span(format)).subspan(24)),
            std::equal(standard.begin(), standard.end(), tail),
            std::equal(b_format.begin(), b_format.end(), tail)};
}
// Whether a format chunk marks the file as B-format: the extensible format,
// all 40 bytes of it read, with PCM or float samples and the B-format GUID.
bool b_format(const std::array<unsigned char, 40>& format, std::uint64_t length,
              std::uint64_t read) {
    if (length < 40 || read != 40 || detail::read_le16(std::as_bytes(std::span(format))) != 0xfffe)
        return false;
    const auto subtype = extensible_subtype(format);
    return subtype.b_format && (subtype.sample == 1 || subtype.sample == 3);
}
// Sony Wave64's GUIDs for its container, its form and its format chunk.
constexpr std::array<unsigned char, 16> w64_riff{0x72, 0x69, 0x66, 0x66, 0x2e, 0x91, 0xcf, 0x11,
                                                 0xa5, 0xd6, 0x28, 0xdb, 0x04, 0xc1, 0x00, 0x00};
constexpr std::array<unsigned char, 16> w64_wave{0x77, 0x61, 0x76, 0x65, 0xf3, 0xac, 0xd3, 0x11,
                                                 0x8c, 0xd1, 0x00, 0xc0, 0x4f, 0x8e, 0xdb, 0x8a};
constexpr std::array<unsigned char, 16> w64_fmt{0x66, 0x6d, 0x74, 0x20, 0xf3, 0xac, 0xd3, 0x11,
                                                0x8c, 0xd1, 0x00, 0xc0, 0x4f, 0x8e, 0xdb, 0x8a};
constexpr std::array<unsigned char, 16> w64_data{0x64, 0x61, 0x74, 0x61, 0xf3, 0xac, 0xd3, 0x11,
                                                 0x8c, 0xd1, 0x00, 0xc0, 0x4f, 0x8e, 0xdb, 0x8a};
// Where a Wave64 file's first format and audio chunks start, after their
// 24-byte headers, and their contents' lengths; a position of 0 for one not
// found before the chunks end or stop making sense.
struct Wave64Chunks {
    std::uint64_t format_at = 0, format_size = 0, data_at = 0, data_size = 0;
};
Wave64Chunks w64_chunks(std::istream& file, std::uint64_t file_size) {
    Wave64Chunks found;
    std::array<unsigned char, 24> bytes{};
    std::uint64_t position = 40;
    for (int chunks = 0; chunks < most_chunks && position <= file_size &&
                         file_size - position >= 24 && !(found.format_at && found.data_at);
         ++chunks) {
        file.seekg(static_cast<std::streamoff>(position));
        file.read(reinterpret_cast<char*>(bytes.data()), 24);
        if (file.gcount() != 24)
            break;
        // A Wave64 chunk's size counts its 24-byte header; chunks start on
        // 8-byte boundaries.
        const auto size = detail::read_le64(std::as_bytes(std::span(bytes)).subspan(16));
        if (size < 24 || size > file_size - position)
            break;
        if (!found.format_at && std::equal(w64_fmt.begin(), w64_fmt.end(), bytes.begin()))
            found = {position + 24, size - 24, found.data_at, found.data_size};
        else if (!found.data_at && std::equal(w64_data.begin(), w64_data.end(), bytes.begin()))
            found = {found.format_at, found.format_size, position + 24, size - 24};
        position += (size + 7) & ~std::uint64_t{7};
    }
    return found;
}
// Whether a file's first 40 bytes are Wave64's container and form GUIDs.
bool wave64_header(std::span<const unsigned char> head) {
    return head.size() >= 40 && std::equal(w64_riff.begin(), w64_riff.end(), head.begin()) &&
           std::equal(w64_wave.begin(), w64_wave.end(), head.begin() + 24);
}
// The problem line every refusal of a file's content starts with.
std::string cannot_read(const std::filesystem::path& path, const std::string& reason) {
    return "cannot read sound file " + detail::utf8_string(path) + ": " + reason;
}
AdvisedError<std::runtime_error> damaged(const std::filesystem::path& path,
                                         const std::string& reason) {
    return AdvisedError<std::runtime_error>(
        {.problem = cannot_read(path, reason),
         .cause = "The file is damaged or incomplete, or is not a sound file.",
         .fix = "Export it again from the program that made it."});
}
// A Wave64 file's part of inspect_header(): whether it is B-format, and the
// samples Convolver decodes itself (IO-12), from one read of its format chunk.
void inspect_wave64(const std::filesystem::path& path, std::istream& file, std::uint64_t file_size,
                    HeaderInspection& found) {
    const auto chunks = w64_chunks(file, file_size);
    if (!chunks.format_at || chunks.format_size < 2)
        return;
    std::array<unsigned char, 40> format{};
    file.clear();
    file.seekg(static_cast<std::streamoff>(chunks.format_at));
    const auto length = std::min<std::uint64_t>(chunks.format_size, 40);
    file.read(reinterpret_cast<char*>(format.data()), static_cast<std::streamsize>(length));
    const auto read = static_cast<std::uint64_t>(file.gcount());
    found.ambisonic = b_format(format, chunks.format_size, read);
    const auto fields = std::as_bytes(std::span(format));
    if (read != length || detail::read_le16(fields) != 0xfffe)
        return;
    if (length < 40)
        throw damaged(path, "its Wave64 format chunk is too short for the extended format");
    const auto subtype = extensible_subtype(format);
    const unsigned channels = detail::read_le16(fields.subspan(2));
    const unsigned block_align = detail::read_le16(fields.subspan(12));
    const unsigned bits = detail::read_le16(fields.subspan(14));
    if (subtype.known() && subtype.sample == 1)
        return; // PCM, which libsndfile reads correctly.
    if (!subtype.known() || subtype.sample != 3 || (bits != 32 && bits != 64))
        throw AdvisedError<std::runtime_error>(
            {.problem =
                 cannot_read(path, "its Wave64 header gives an encoding this program would decode "
                                   "wrongly"),
             .cause =
                 "It uses the extended format (WAVE_FORMAT_EXTENSIBLE) with samples that are "
                 "neither "
                 "PCM nor 32- or 64-bit float, such as A-law or µ-law, which Convolver does not "
                 "read from a Wave64 file.",
             .fix = "Convert it to WAV, RF64 or Wave64 with PCM or float samples, for example with "
                    "SoX "
                    "or FFmpeg."});
    const unsigned width = bits / 8;
    if (!channels || block_align != channels * width)
        throw damaged(path, "its Wave64 format chunk gives a frame size that does not match "
                            "its channels and sample size");
    if (!chunks.data_at)
        throw damaged(path, "its Wave64 audio chunk is missing or cut short");
    if (chunks.data_size % block_align)
        throw damaged(path, "its Wave64 audio ends with an incomplete frame");
    found.stored =
        StoredSamples{{static_cast<int>(std::min<std::uint32_t>(
                           detail::read_le32(fields.subspan(4)), std::numeric_limits<int>::max())),
                       channels},
                      {bits == 32 ? SampleType::float32 : SampleType::float64, false},
                      chunks.data_at,
                      chunks.data_size / block_align,
                      found.ambisonic};
}
} // namespace
void fill_in_sizes(const WaveSizes& sizes, std::uint64_t position,
                   std::span<unsigned char> bytes) noexcept {
    const auto put = [&](std::uint64_t at, std::uint32_t value) {
        for (unsigned i = 0; i < 4; ++i)
            if (at + i >= position && at + i - position < bytes.size())
                bytes[static_cast<std::size_t>(at + i - position)] =
                    static_cast<unsigned char>((value >> (8 * i)) & 0xffU);
    };
    put(4, sizes.riff_size);
    if (sizes.data_size_at)
        put(sizes.data_size_at, sizes.data_size);
}
HeaderInspection inspect_header(const std::filesystem::path& path) {
    HeaderInspection found;
    // Opening anything but a regular file could block (a named pipe) or
    // consume data that cannot be read again.
    std::error_code ec;
    if (path == "-" || !std::filesystem::is_regular_file(path, ec))
        return found;
    std::ifstream file(path, std::ios::binary);
    std::array<unsigned char, 40> head{};
    file.read(reinterpret_cast<char*>(head.data()), head.size());
    const auto first = std::span(head).first(static_cast<std::size_t>(file.gcount()));
    found.marker = marker_of(first);
    const std::uint64_t file_size = std::filesystem::file_size(path, ec);
    // RIFF, RF64, BW64 and Wave64 ("riff") all start with a container marker.
    if (ec || found.marker != HeaderMarker::container)
        return found;
    try {
        if (wave64_header(first)) {
            inspect_wave64(path, file, file_size, found);
        } else {
            const bool riff =
                std::string_view(reinterpret_cast<const char*>(head.data()), 4) == "RIFF";
            std::optional<FormatChunk> format;
            try {
                const auto walk = walk_riff(file, file_size, riff);
                found.unsized = walk.unsized;
                format = walk.format;
            } catch (const std::runtime_error& e) {
                // One place turns the path into text, whichever advice follows.
                const auto* unsized = dynamic_cast<const UnsizedRefusal*>(&e);
                found.refusal =
                    std::make_exception_ptr(convolver::detail::AdvisedError<std::runtime_error>(
                        {.problem = cannot_read(path, e.what()),
                         .cause =
                             unsized ? unsized->cause
                                     : "The file is damaged or incomplete, or is not a sound file.",
                         .fix = unsized ? unsized->fix
                                        : "Export it again from the program that made it."}));
            }
            // The B-format marking is looked for in the whole file, as before
            // PERF-40: a WAV whose RIFF size ends before its format chunk can
            // still be read by libsndfile, and must not play as true stereo.
            if (!format && riff)
                format = walk_riff(file, file_size, false).format;
            if (format)
                found.ambisonic = b_format(format->bytes, format->length, format->read);
        }
    } catch (const std::runtime_error&) {
        found.refusal = std::current_exception();
    }
    return found;
}
std::optional<WaveSizes> validate_wave(const std::filesystem::path& path) {
    const auto found = inspect_header(path);
    found.check();
    return found.unsized;
}
bool ambisonic_b_format(const std::filesystem::path& path) noexcept {
    try {
        return inspect_header(path).ambisonic;
    } catch (...) {
        return false;
    }
}
std::optional<ExtensibleFields> declared_extensible(const std::filesystem::path& path) {
    std::error_code ec;
    const std::uint64_t file_size = std::filesystem::file_size(path, ec);
    std::ifstream file(path, std::ios::binary);
    if (ec || !file)
        return std::nullopt;
    const auto format = walk_riff(file, file_size, false).format;
    if (!format || format->length < 40 || format->read < 24)
        return std::nullopt;
    const auto bytes = std::as_bytes(std::span(format->bytes));
    if (detail::read_le16(bytes) != 0xfffe)
        return std::nullopt;
    return ExtensibleFields{detail::read_le16(bytes.subspan(18)),
                            detail::read_le32(bytes.subspan(20)), format->at + 18};
}
void validate_audio_info(AudioInfo info) {
    if (info.sample_rate <= 0 || info.sample_rate > max_sample_rate || info.channels == 0 ||
        info.channels > max_channel_count)
        throw std::invalid_argument("audio rate must be 1.." + std::to_string(max_sample_rate) +
                                    " Hz and channels 1.." + std::to_string(max_channel_count));
}
Advice unsupported_rate(const std::filesystem::path& path, double rate) {
    const bool whole = rate == std::floor(rate);
    const auto hertz = whole && std::fabs(rate) < 1e15 ? std::to_string(std::int64_t(rate))
                                                       : general_text(rate, 9);
    if (!whole && rate > 0 && rate <= max_sample_rate)
        return {.problem = "unsupported sound file " + detail::utf8_string(path) +
                           ": its sample rate, " + hertz + " Hz, is not a whole number of hertz",
                .cause = "Convolver reads sound files at a whole number of hertz.",
                .fix = "Resample it, for example with SoX or FFmpeg."};
    const auto most = std::to_string(max_sample_rate);
    return {
        .problem = "unsupported sound file " + detail::utf8_string(path) + ": its sample rate, " +
                   hertz + " Hz, is outside 1 to " + most + " Hz",
        .cause = "Convolver reads sound files from 1 to " + most +
                 " Hz; a rate outside that range usually means the file is damaged.",
        .fix =
            "Export it again from the program that made it, or resample it, for example with SoX "
            "or FFmpeg."};
}
void validate_file_info(const std::filesystem::path& path, AudioInfo info) {
    // The file's own metadata is out of range: a data error, not a caller error.
    if (info.sample_rate <= 0 || info.sample_rate > max_sample_rate)
        throw AdvisedError<std::runtime_error>(unsupported_rate(path, info.sample_rate));
    if (info.channels == 0 || info.channels > max_channel_count) {
        const auto most = std::to_string(max_channel_count);
        throw AdvisedError<std::runtime_error>(
            {.problem = "unsupported sound file " + detail::utf8_string(path) +
                        (info.channels ? ": it has " + std::to_string(info.channels) +
                                             " channels, more than Convolver's " + most
                                       : std::string(": it has no channels")),
             .cause = "Convolver reads sound files with 1 to " + most + " channels.",
             .fix = info.channels
                        ? "Split it into files with fewer channels, for example with SoX or "
                          "FFmpeg, and name them in a .cfg."
                        : "Export it again from the program that made it."});
    }
}
Advice open_refusal(const std::filesystem::path& path, OpenRefusal why, std::string_view reason,
                    std::string_view hint) {
    const auto with_detail = [&](std::string cause) { return cause + system_words(reason) + "."; };
    Advice a{.problem = "cannot open sound file " + detail::utf8_string(path)};
    std::error_code ec;
    switch (why) {
    case OpenRefusal::missing:
        if (path == "-") {
            a.cause = "A filter is read from a file, not from standard input.";
            a.fix = "Name the filter's file.";
        } else if (std::filesystem::exists(path, ec)) {
            a.cause = "The path leads to a folder or something else that is not a file.";
            a.fix = "Choose the sound file itself.";
        } else if (auto failure = open_failure(path)) {
            // ROBUST-14: beneath a folder that may not be searched, whether
            // the file is there cannot be told.
            a.cause = std::move(failure->cause);
            a.fix = std::move(failure->fix);
            a.note = std::string(hint);
        } else {
            a.cause = "There is no file at that path.";
            a.fix = "Check the name and folder.";
            a.note = "Letter case counts on Linux and on case-sensitive macOS volumes.";
        }
        break;
    case OpenRefusal::access:
        if (auto service = hosting_service_advice(path, system_words(reason))) {
            // AU-22: no access the window can ask for reaches that folder.
            a.cause = std::move(service->cause);
            a.fix = std::move(service->fix);
            break;
        }
        a.cause = with_detail("The file is there, but the system did not let this program read it");
        a.fix = std::string(permissions_fix);
        a.note = std::string(hint);
        break;
    case OpenRefusal::damaged:
        a.cause = with_detail("The file is damaged or incomplete, or is not a sound file");
        a.fix = "Export it again from the program that made it, or convert it to WAV (PCM or "
                "float), for example with SoX or FFmpeg.";
        break;
    case OpenRefusal::encoding:
        a.cause = with_detail("This kind of file can be read, but not the encoding inside it");
        a.fix = "Convert it to WAV (PCM or float), for example with SoX or FFmpeg.";
        break;
    case OpenRefusal::other:
        a.cause = with_detail("The system could not read it");
        a.fix = "Check that the file is complete and that its drive is still connected, or convert "
                "it to WAV (PCM or float), for example with SoX or FFmpeg.";
        break;
    }
    return a;
}
std::string system_words(std::string_view reason) {
    // libsndfile's prefix for the system's own words.
    if (reason.starts_with("System error : "))
        reason.remove_prefix(15);
    while (!reason.empty() &&
           (reason.back() == '.' || reason.back() == ' ' || reason.back() == '\n'))
        reason.remove_suffix(1);
    return reason.empty() ? std::string() : " (" + std::string(reason) + ")";
}
Advice read_failure(const std::filesystem::path& path, std::string_view reason, bool closing) {
    const auto system = system_words(reason);
    if (path == "-")
        return {.problem = closing ? "cannot finish reading standard input"
                                   : "cannot read standard input: reading stopped part way",
                .cause = "The system reported a fault while reading it" + system + ".",
                .fix =
                    "Check the command that sends the audio to standard input, then run it again."};
    const auto name = detail::utf8_string(path);
    return {.problem = closing ? "cannot finish reading sound file " + name
                               : "cannot read sound file " + name + ": reading stopped part way",
            .cause = (closing ? "The system reported a fault as the file was closed"
                              : "The system reported a fault while reading it") +
                     system + ".",
            .fix = "Check that the file is still there and its drive still connected, then load it "
                   "again."};
}
namespace {
// Samples read with the standard library and decoded by decode_raw_samples().
class StoredSampleFile final : public SoundFile {
  public:
    StoredSampleFile(const std::filesystem::path& path, const StoredSamples& samples,
                     bool headerless, std::string_view hint)
        : samples_(samples), width_(raw_sample_bytes(samples.encoding.sample)), path_(path),
          headerless_(headerless) {
        validate_file_info(path, samples.info);
        frame_bytes_ = width_ * samples.info.channels;
        file_.open(path, std::ios::binary);
        if (file_)
            file_.seekg(static_cast<std::streamoff>(samples.offset));
        if (!file_) {
            std::error_code ec;
            throw AdvisedError<std::runtime_error>(open_refusal(
                path,
                std::filesystem::exists(path, ec) ? OpenRefusal::access : OpenRefusal::missing, {},
                hint));
        }
    }
    AudioInfo info() const noexcept override {
        return samples_.info;
    }
    std::optional<std::size_t> declared_frames() const noexcept override {
        return declared_count(samples_.frames);
    }
    bool ambisonic() const noexcept override {
        return samples_.ambisonic;
    }
    std::size_t read(std::span<float> data) override {
        if (!file_.is_open())
            throw std::logic_error("audio reader is closed");
        const auto channels = samples_.info.channels;
        if (data.size() % channels)
            throw std::invalid_argument("audio buffer must contain complete frames");
        const auto frames = static_cast<std::size_t>(
            std::min<std::uint64_t>(data.size() / channels, samples_.frames - position_));
        bytes_.resize(frames * frame_bytes_);
        file_.read(reinterpret_cast<char*>(bytes_.data()),
                   static_cast<std::streamsize>(bytes_.size()));
        const auto got = static_cast<std::size_t>(file_.gcount());
        if (file_.bad())
            throw AdvisedError<std::runtime_error>(read_failure(path_, {}));
        if (got % frame_bytes_) {
            if (headerless_)
                throw AdvisedError<std::runtime_error>(raw_incomplete_frame());
            throw damaged(path_, "its audio ends with an incomplete frame");
        }
        // ROBUST-21: the frames asked for lie within the length found when
        // the file was opened, so fewer means the file was cut short since
        // (it is being written or replaced), not the end of its audio.
        if (got < bytes_.size())
            throw damaged(path_, headerless_
                                     ? "its audio ends before the length it had when opened"
                                     : "its audio ends before the length its header records");
        const auto encoding = headerless_ ? std::optional(samples_.encoding) : std::nullopt;
        decode_raw_samples(bytes_.data(), got / width_, samples_.encoding, width_, data.data());
        for (std::size_t i = 0; i < got / width_; ++i) {
            if (!finite_sample(data[i]))
                throw AdvisedError<std::runtime_error>(
                    invalid_sample_message(path_, position_ + i / channels, i % channels + 1,
                                           samples_.info.sample_rate, encoding));
        }
        position_ += got / frame_bytes_;
        return got / frame_bytes_;
    }
    void close() override {
        file_.close();
    }

  private:
    StoredSamples samples_;
    std::size_t width_, frame_bytes_ = 1;
    std::ifstream file_;
    std::vector<std::byte> bytes_;
    std::filesystem::path path_;
    bool headerless_;
    std::uint64_t position_ = 0; // Frames read so far, for messages.
};
} // namespace
std::unique_ptr<SoundFile> open_stored_samples(const std::filesystem::path& path,
                                               const StoredSamples& samples, bool headerless,
                                               std::string_view hint) {
    return std::make_unique<StoredSampleFile>(path, samples, headerless, hint);
}
std::string sample_position(std::uint64_t frame, std::size_t channel, int sample_rate) {
    const auto seconds =
        detail::fixed_text(sample_rate > 0 ? static_cast<double>(frame) / sample_rate : 0.0, 3);
    return "at " + seconds + " s (frame " + std::to_string(frame) + "), channel " +
           std::to_string(channel);
}
Advice invalid_sample_message(const std::filesystem::path& path, std::uint64_t frame,
                              std::size_t channel, int sample_rate,
                              std::optional<RawEncoding> raw) {
    const bool stream = path == "-";
    Advice a{.problem =
                 std::string(stream ? "cannot read audio from standard input"
                                    : "cannot read sound file " + detail::utf8_string(path)) +
                 ": invalid sample (not a number, or infinite) " +
                 sample_position(frame, channel, sample_rate)};
    if (raw) {
        a.cause = "Headerless samples were read as " + raw_encoding_name(*raw) +
                  ", and these bytes are not a valid sample of that type.";
        a.fix = "If they are stored in another type, say which (--raw-format for --input, "
                "--raw-filter-format for a filter).";
        a.note = "Otherwise the program that wrote them produced invalid samples.";
    } else {
        a.cause = "Sound files should hold only finite samples: the file is damaged, or the "
                  "program that made it wrote invalid samples.";
        a.fix = "Export it again from that program.";
    }
    return a;
}
std::size_t raw_sample_bytes(SampleType sample) {
    switch (sample) {
    case SampleType::pcm16:
        return 2;
    case SampleType::pcm24:
        return 3;
    case SampleType::pcm32:
    case SampleType::float32:
        return 4;
    case SampleType::float64:
        return 8;
    default:
        throw std::invalid_argument("RAW samples must be pcm16, pcm24, pcm32, float32 or float64");
    }
}
float decode_raw(const std::byte* p, RawEncoding e, std::size_t width) noexcept {
    std::uint64_t v = 0;
    // The readers pass raw_sample_bytes(), 2 to 8; 0 or more than 8 is no sample.
    if (width == 0 || width > sizeof v)
        return std::numeric_limits<float>::quiet_NaN();
    for (std::size_t i = 0; i < width; ++i) {
        const auto byte = std::to_integer<std::uint64_t>(p[e.big_endian ? i : width - 1 - i]);
        v = (v << 8) | byte;
    }
    switch (e.sample) {
    case SampleType::float32:
        return std::bit_cast<float>(static_cast<std::uint32_t>(v));
    case SampleType::float64:
        return static_cast<float>(std::bit_cast<double>(v));
    default: {
        // Sign-extend from the sample width, then scale exactly.
        const auto bits = static_cast<int>(8 * width);
        const auto shift = 64 - bits;
        const auto value = static_cast<std::int64_t>(v << shift) >> shift;
        return static_cast<float>(static_cast<double>(value) * std::ldexp(1.0, 1 - bits));
    }
    }
}

namespace {
// PERF-42: one sample of W bytes as an unsigned integer, in the file's order;
// with W known, compilers make it a load and, where needed, a byte swap.
template <std::size_t W, bool Big> std::uint64_t assemble(const std::byte* p) noexcept {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < W; ++i)
        v = (v << 8) | std::to_integer<std::uint64_t>(p[Big ? i : W - 1 - i]);
    return v;
}
// Each as decode_raw() decodes it, the scale found once.
template <std::size_t W, bool Big>
void decode_integers(const std::byte* p, std::size_t count, float* out) noexcept {
    constexpr int bits = static_cast<int>(8 * W);
    constexpr int shift = 64 - bits;
    const double scale = std::ldexp(1.0, 1 - bits);
    for (std::size_t i = 0; i < count; ++i) {
        const auto value = static_cast<std::int64_t>(assemble<W, Big>(p + i * W) << shift) >> shift;
        out[i] = static_cast<float>(static_cast<double>(value) * scale);
    }
}
template <bool Big>
void decode_block(const std::byte* p, std::size_t count, SampleType sample, float* out) noexcept {
    switch (sample) {
    case SampleType::float32:
        // In the machine's own order the bytes are the floats.
        if constexpr (Big == (std::endian::native == std::endian::big))
            std::memcpy(out, p, count * sizeof(float));
        else
            for (std::size_t i = 0; i < count; ++i)
                out[i] =
                    std::bit_cast<float>(static_cast<std::uint32_t>(assemble<4, Big>(p + 4 * i)));
        return;
    case SampleType::float64:
        for (std::size_t i = 0; i < count; ++i)
            out[i] = static_cast<float>(std::bit_cast<double>(assemble<8, Big>(p + 8 * i)));
        return;
    case SampleType::pcm16:
        decode_integers<2, Big>(p, count, out);
        return;
    case SampleType::pcm24:
        decode_integers<3, Big>(p, count, out);
        return;
    default: // pcm32; decode_raw_samples() lets nothing else here.
        decode_integers<4, Big>(p, count, out);
        return;
    }
}
} // namespace

void decode_raw_samples(const std::byte* p, std::size_t count, RawEncoding e, std::size_t width,
                        float* out) noexcept {
    if (count == 0)
        return; // An empty file's buffer may be null, which memcpy may not be given.
    std::size_t expected = 0;
    switch (e.sample) {
    case SampleType::pcm16:
        expected = 2;
        break;
    case SampleType::pcm24:
        expected = 3;
        break;
    case SampleType::pcm32:
    case SampleType::float32:
        expected = 4;
        break;
    case SampleType::float64:
        expected = 8;
        break;
    default:
        break;
    }
    if (width != expected || expected == 0) {
        // Not a width a reader keeps (IO-14): sample by sample, as before.
        for (std::size_t i = 0; i < count; ++i)
            out[i] = decode_raw(p + i * width, e, width);
        return;
    }
    if (e.big_endian)
        decode_block<true>(p, count, e.sample, out);
    else
        decode_block<false>(p, count, e.sample, out);
}
} // namespace detail

std::optional<RawEncoding> parse_raw_encoding(std::string_view name) noexcept {
    if (name.size() != 5 || (name.substr(3) != "le" && name.substr(3) != "be"))
        return std::nullopt;
    constexpr std::pair<std::string_view, SampleType> samples[]{{"s16", SampleType::pcm16},
                                                                {"s24", SampleType::pcm24},
                                                                {"s32", SampleType::pcm32},
                                                                {"f32", SampleType::float32},
                                                                {"f64", SampleType::float64}};
    for (const auto& [text, value] : samples)
        if (name.substr(0, 3) == text)
            return RawEncoding{value, name.substr(3) == "be"};
    return std::nullopt;
}
std::string raw_encoding_name(RawEncoding encoding) {
    std::string name;
    switch (encoding.sample) {
    case SampleType::pcm16:
        name = "s16";
        break;
    case SampleType::pcm24:
        name = "s24";
        break;
    case SampleType::pcm32:
        name = "s32";
        break;
    case SampleType::float32:
        name = "f32";
        break;
    case SampleType::float64:
        name = "f64";
        break;
    default:
        throw std::invalid_argument("raw streams have no 8-bit sample type");
    }
    return name + (encoding.big_endian ? "be" : "le");
}
} // namespace convolver
