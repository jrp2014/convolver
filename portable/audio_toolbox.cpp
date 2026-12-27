// SPDX-License-Identifier: GPL-2.0-or-later
// AU-6: filter files read with macOS's own AudioToolbox (ExtAudioFile), so the
// Audio Unit links nothing beyond macOS (jrp's decision, 30 October 2026).
// It reads what the libsndfile reader reads, with the same checks around it:
// truncated WAVs are refused (inspect_header), the rate and channel limits are
// the same, and nonfinite samples are an error. Headerless .pcm and .raw
// filters, and the float samples of an extensible Wave64 file (IO-12), are
// decoded by the shared code (open_stored_samples()), as io.cpp decodes
// them. Integer samples become floats by the same exact scaling;
// tests/native/audio_toolbox_tests.cpp
// compares the two readers on every format both read.
#include "advice.hpp"
#include "config_parse.hpp"
#include "convolver/engine.hpp"
#include "immortal.hpp"
#include "sound_files.hpp"
#include "utf8.hpp"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <fcntl.h>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace convolver::detail {
namespace {
// DIAG-29: the note open_refusal() adds where a sandbox can be the reason.
// AU-22: GarageBand's own case, Apple's Audio Unit hosting process, has
// advice of its own (hosting_service_advice()).
constexpr auto sandbox_hint = "A host that runs plug-ins in a sandbox can keep a plug-in from "
                              "reading some folders, even a file chosen in its window.";
// Carbon's file errors (MacErrors.h), which Core Audio passes on.
constexpr OSStatus file_not_found = -43, permission_error = -54, access_denied = -5000;
// A Core Audio status as Apple documents it: four characters when they are
// printable, otherwise the number.
std::string status_code(OSStatus status) {
    const auto code = static_cast<std::uint32_t>(status);
    std::string text;
    for (int shift = 24; shift >= 0; shift -= 8) {
        const auto c = static_cast<char>((code >> shift) & 0xffU);
        if (c < 32 || c > 126)
            return "Core Audio error " + std::to_string(status);
        text += c;
    }
    return "Core Audio error '" + text + "'";
}
// What a Core Audio status means for someone choosing a filter file, with
// the code itself in the cause.
Advice refusal(const std::filesystem::path& path, OSStatus status) {
    switch (status) {
    case kAudioFileUnsupportedFileTypeError:
        return open_refusal(path, OpenRefusal::damaged,
                            "macOS does not recognise it as a sound file: " + status_code(status));
    case kAudioFileUnsupportedDataFormatError:
        return open_refusal(path, OpenRefusal::encoding, status_code(status));
    case kAudioFileInvalidFileError:
    case kAudioFileInvalidChunkError:
    case kAudioFileInvalidPacketOffsetError:
    case kAudioFileEndOfFileError:
        return open_refusal(path, OpenRefusal::damaged, status_code(status));
    case kAudioFilePermissionsError:
    case permission_error:
    case access_denied:
    // require_file() has found a regular file, so one not found now is
    // most often hidden by a sandbox.
    case file_not_found:
        return open_refusal(path, OpenRefusal::access, status_code(status), sandbox_hint);
    default:
        return open_refusal(path, OpenRefusal::other, status_code(status));
    }
}
// What both readers check before opening: a regular file, not standard input.
void require_file(const std::filesystem::path& path) {
    std::error_code ec;
    if (path == "-" || !std::filesystem::is_regular_file(path, ec))
        throw AdvisedError<std::runtime_error>(
            open_refusal(path, OpenRefusal::missing, {}, sandbox_hint));
}

// IO-11: a WAV whose sizes were never filled in, as AudioToolbox is shown it:
// the file's own bytes with the sizes its header should have had written
// over the unfilled ones. Left to open such a file itself, AudioToolbox reads
// its audio short of where libsndfile ends: five mono 24-bit frames as four
// and six as five (native.audio_toolbox, PR #176, runs 42715853793 and
// 42796865380). The calls are the ones Apple gives for a file the caller
// reads (AudioFileOpenWithCallbacks, then ExtAudioFileWrapAudioFileID).
struct SizedWave {
    int descriptor = -1;
    WaveSizes sizes;
    SizedWave() = default;
    SizedWave(const SizedWave&) = delete;
    SizedWave& operator=(const SizedWave&) = delete;
    ~SizedWave() {
        if (descriptor >= 0)
            ::close(descriptor);
    }
    // AudioFile_ReadProc: fewer bytes than asked for only at the end.
    static OSStatus read(void* self, SInt64 position, UInt32 count, void* buffer, UInt32* actual) {
        const auto& wave = *static_cast<const SizedWave*>(self);
        auto* out = static_cast<unsigned char*>(buffer);
        *actual = 0;
        if (position < 0)
            return kAudioFilePositionError;
        UInt32 done = 0;
        while (done < count) {
            const auto got = ::pread(wave.descriptor, out + done, count - done,
                                     static_cast<off_t>(position) + static_cast<off_t>(done));
            if (got < 0 && errno == EINTR)
                continue;
            if (got < 0)
                return kAudioFileUnspecifiedError;
            if (got == 0)
                break;
            done += static_cast<UInt32>(got);
        }
        fill_in_sizes(wave.sizes, static_cast<std::uint64_t>(position),
                      std::span<unsigned char>(out, done));
        *actual = done;
        return noErr;
    }
    // AudioFile_GetSizeProc: what the RIFF size, once filled in, says.
    static SInt64 length(void* self) {
        return SInt64{static_cast<const SizedWave*>(self)->sizes.riff_size} + 8;
    }
};

// A file read through its header by ExtAudioFile, decoded to 32-bit floats.
class ToolboxFile final : public SoundFile {
  public:
    // PERF-40: `header` is what inspect_header() found, so the file is opened
    // once for that and once by AudioToolbox.
    ToolboxFile(const std::filesystem::path& path, const HeaderInspection& header)
        : path_(path), ambisonic_(header.ambisonic) {
        require_file(path);
        // Held by file_ from here on, so every refusal below disposes of it
        // (jrp's review: a file refused after opening was left open).
        OSStatus opened = noErr;
        if (const auto& sizes = header.unsized) {
            file_.wave = std::make_unique<SizedWave>();
            file_.wave->sizes = *sizes;
            file_.wave->descriptor = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
            if (file_.wave->descriptor < 0) {
                const std::error_code error(errno, std::generic_category());
                throw AdvisedError<std::runtime_error>(
                    access_refused(error)
                        ? open_refusal(path, OpenRefusal::access, error.message(), sandbox_hint)
                        : open_refusal(path, OpenRefusal::other, error.message()));
            }
            opened = AudioFileOpenWithCallbacks(file_.wave.get(), &SizedWave::read, nullptr,
                                                &SizedWave::length, nullptr, kAudioFileWAVEType,
                                                &file_.audio_file);
            if (opened != noErr)
                file_.audio_file = nullptr;
            else
                opened = ExtAudioFileWrapAudioFileID(file_.audio_file, false, &file_.ref);
        } else {
            const auto& native = path.native();
            CFURLRef url = CFURLCreateFromFileSystemRepresentation(
                kCFAllocatorDefault, reinterpret_cast<const UInt8*>(native.data()),
                static_cast<CFIndex>(native.size()), false);
            if (!url)
                throw AdvisedError<std::runtime_error>(
                    open_refusal(path, OpenRefusal::other, "macOS cannot use the path"));
            opened = ExtAudioFileOpenURL(url, &file_.ref);
            CFRelease(url);
        }
        if (opened != noErr) {
            file_.ref = nullptr;
            throw AdvisedError<std::runtime_error>(refusal(path, opened));
        }
        AudioStreamBasicDescription format{};
        UInt32 size = sizeof format;
        if (const auto status = ExtAudioFileGetProperty(
                file_.ref, kExtAudioFileProperty_FileDataFormat, &size, &format))
            throw AdvisedError<std::runtime_error>(refusal(path, status));
        const double rate = format.mSampleRate;
        if (!(rate >= 1 && rate <= max_sample_rate) || rate != std::floor(rate))
            throw AdvisedError<std::runtime_error>(unsupported_rate(path, rate));
        info_ = {static_cast<int>(rate), format.mChannelsPerFrame};
        validate_file_info(path, info_);
        AudioStreamBasicDescription client{};
        client.mSampleRate = rate;
        client.mFormatID = kAudioFormatLinearPCM;
        client.mFormatFlags = kAudioFormatFlagsNativeFloatPacked;
        client.mChannelsPerFrame = format.mChannelsPerFrame;
        client.mBitsPerChannel = 32;
        client.mFramesPerPacket = 1;
        client.mBytesPerFrame = client.mBytesPerPacket = 4 * format.mChannelsPerFrame;
        if (const auto status = ExtAudioFileSetProperty(
                file_.ref, kExtAudioFileProperty_ClientDataFormat, sizeof client, &client))
            throw AdvisedError<std::runtime_error>(refusal(path, status));
        SInt64 frames = 0;
        size = sizeof frames;
        if (ExtAudioFileGetProperty(file_.ref, kExtAudioFileProperty_FileLengthFrames, &size,
                                    &frames) == noErr &&
            frames >= 0)
            frames_ = declared_count(static_cast<std::uint64_t>(frames));
    }
    ToolboxFile(const ToolboxFile&) = delete;
    ToolboxFile& operator=(const ToolboxFile&) = delete;
    AudioInfo info() const noexcept override {
        return info_;
    }
    std::optional<std::size_t> declared_frames() const noexcept override {
        return frames_;
    }
    bool ambisonic() const noexcept override {
        return ambisonic_;
    }
    std::size_t read(std::span<float> data) override {
        if (!file_.ref)
            throw std::logic_error("audio reader is closed");
        const auto channels = info_.channels;
        if (data.size() % channels)
            throw std::invalid_argument("audio buffer must contain complete frames");
        const auto most = std::numeric_limits<UInt32>::max() / (4 * channels);
        auto frames = static_cast<UInt32>(std::min<std::size_t>(data.size() / channels, most));
        if (!frames)
            return 0;
        AudioBufferList buffers{};
        buffers.mNumberBuffers = 1;
        buffers.mBuffers[0].mNumberChannels = static_cast<UInt32>(channels);
        buffers.mBuffers[0].mDataByteSize = frames * 4 * static_cast<UInt32>(channels);
        buffers.mBuffers[0].mData = data.data();
        if (const auto status = ExtAudioFileRead(file_.ref, &frames, &buffers))
            throw AdvisedError<std::runtime_error>(read_failure(path_, status_code(status)));
        for (std::size_t i = 0; i < std::size_t{frames} * channels; ++i)
            if (!std::isfinite(data[i]))
                throw AdvisedError<std::runtime_error>(invalid_sample_message(
                    path_, position_ + i / channels, i % channels + 1, info_.sample_rate));
        position_ += frames;
        return frames;
    }
    void close() override {
        const auto ref = std::exchange(file_.ref, nullptr);
        const OSStatus status = ref ? ExtAudioFileDispose(ref) : noErr;
        file_.close_audio_file();
        if (status != noErr)
            throw AdvisedError<std::runtime_error>(read_failure(path_, status_code(status), true));
    }

  private:
    // Owns the open file: disposed of by the destructor, which also runs
    // when the constructor throws after opening.
    struct Handle {
        ExtAudioFileRef ref = nullptr;
        // Only for a WAV shown with its sizes filled in: the audio file that
        // ref wraps and does not own, and what its callbacks read from.
        AudioFileID audio_file = nullptr;
        std::unique_ptr<SizedWave> wave;
        Handle() = default;
        Handle(const Handle&) = delete;
        Handle& operator=(const Handle&) = delete;
        // After ref is disposed of, which may still read through it.
        void close_audio_file() noexcept {
            if (const auto id = std::exchange(audio_file, nullptr))
                AudioFileClose(id);
            wave.reset();
        }
        ~Handle() {
            if (ref)
                ExtAudioFileDispose(ref);
            close_audio_file();
        }
    };
    Handle file_;
    AudioInfo info_{};
    std::optional<std::size_t> frames_;
    std::filesystem::path path_;
    bool ambisonic_ = false;
    std::uint64_t position_ = 0; // Frames read so far, for messages.
};

// A headerless file, decoded as io.cpp decodes one, by open_stored_samples().
std::unique_ptr<SoundFile> open_raw_file(const std::filesystem::path& path, RawSpec spec,
                                         RawEncoding encoding) {
    validate_audio_info(spec);
    require_file(path);
    // Opened first, so a file the sandbox hides is reported as that.
    if (const auto error = open_error(path))
        throw AdvisedError<std::runtime_error>(
            open_refusal(path, access_refused(error) ? OpenRefusal::access : OpenRefusal::other,
                         error.message(), sandbox_hint));
    std::error_code ec;
    const auto bytes = std::filesystem::file_size(path, ec);
    if (ec)
        throw AdvisedError<std::runtime_error>(
            open_refusal(path, OpenRefusal::other, ec.message()));
    const auto frame_bytes = raw_sample_bytes(encoding.sample) * spec.channels;
    if (bytes % frame_bytes)
        throw AdvisedError<std::runtime_error>(raw_incomplete_frame());
    return open_stored_samples(path, {spec, encoding, 0, bytes / frame_bytes}, true, sandbox_hint);
}

// A .pcm or .raw filter is read through a header only when it starts with a
// container marker. libsndfile also recognises a few formats without one;
// AudioToolbox guesses from content more freely, and a raw filter misread as,
// say, MPEG audio would play the wrong filter.
bool recognised(const std::filesystem::path& path) {
    return header_marker(path) == HeaderMarker::container;
}
} // namespace

const SoundFiles& audio_toolbox_files() {
    struct Cached {
        SoundFiles files{
            [](const std::filesystem::path& path) -> std::unique_ptr<SoundFile> {
                // A .pcm or .raw file without a container marker is a headerless
                // filter, read only as a .cfg names one (with its rate and
                // channels). Chosen or listed directly, ExtAudioFile could take
                // its samples for some other format and play noise as the filter
                // (the fourth review); libsndfile refuses such a file.
                const auto header = inspect_header(path);
                if (raw_filter_name(path) && header.marker != HeaderMarker::container)
                    throw AdvisedError<std::runtime_error>(
                        {.problem = "cannot open sound file " + utf8_string(path) +
                                    ": a headerless .pcm or .raw filter is read only when a .cfg "
                                    "names it",
                         .cause = "The file has no header, so its sample rate and channels are not "
                                  "known.",
                         .fix = "Name it in a .cfg, which gives its rate and channels, or convert "
                                "it to WAV, for example with SoX."});
                // A damaged WAV is refused as the libsndfile reader refuses it.
                // IO-12: stored samples are read as that reader reads them,
                // whatever AudioToolbox would make of them.
                header.check();
                if (const auto& stored = header.stored)
                    return open_stored_samples(path, *stored, false, sandbox_hint);
                return std::make_unique<ToolboxFile>(path, header);
            },
            open_raw_file,
            recognised,
            {},
            /*probe_text_first=*/true};
    };
    static detail::Immortal<Cached> cached;
    return cached.get().files;
}
} // namespace convolver::detail
