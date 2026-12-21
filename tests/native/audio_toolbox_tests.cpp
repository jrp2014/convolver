// SPDX-License-Identifier: GPL-2.0-or-later
// AU-6: the Audio Unit reads filter files with macOS's AudioToolbox, the tools
// with libsndfile. Every filter both can read must give the same configuration,
// sample for sample, and the files either refuses must be refused by both,
// with the same diagnostic code. macOS only, as the reader is.
#include "advice.hpp"
#include "b_format.hpp"
#include "config_parse.hpp"
#include "convolver/io.hpp"
#include "require.hpp"
#include "riff_wave.hpp"
#include "sound_files.hpp"
#include "temp_path.hpp"
#include "wave64.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace convolver;
using namespace std::string_literals;
namespace {
const detail::SoundFiles& under_test() {
    return detail::audio_toolbox_files();
}
using ::convolver::test::require;
void text_file(const fs::path& p, const std::string& s) {
    std::ofstream f(p, std::ios::binary);
    f << s;
    if (!f)
        throw std::runtime_error("fixture write failed");
}
// Three channels of different, deterministic values across the full range,
// with the extremes and a few small values each sample type must keep.
std::vector<float> samples(std::size_t channels, std::size_t frames) {
    std::vector<float> data(channels * frames);
    std::uint32_t state = 12345;
    for (auto& x : data) {
        state = state * 1664525u + 1013904223u;
        x = static_cast<float>(static_cast<int>(state >> 8) - (1 << 23)) / float(1 << 23);
    }
    data[0] = 1.0f - 1.0f / 32768;
    data[1] = -1.0f;
    data[2] = 1.0f / 32768;
    return data;
}
// A mono IEEE-float WAV of `values`, as 32 or 64-bit samples, written by hand
// so that it can hold values a writer would refuse.
void float_wav(const fs::path& path, const std::vector<double>& values, int bits) {
    std::string out;
    const auto put = [&](std::uint64_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            out += static_cast<char>((value >> (8 * i)) & 0xffU);
    };
    const auto width = static_cast<std::uint32_t>(bits / 8);
    const auto data = static_cast<std::uint32_t>(values.size()) * width;
    out += "RIFF";
    put(4 + 26 + 12 + 8 + data, 4);
    out += "WAVEfmt ";
    put(18, 4);
    put(3, 2); // IEEE float
    put(1, 2);
    put(48000, 4);
    put(48000 * width, 4);
    put(width, 2);
    put(static_cast<std::uint64_t>(bits), 2);
    put(0, 2);
    out += "fact";
    put(4, 4);
    put(values.size(), 4);
    out += "data";
    put(data, 4);
    for (const auto x : values)
        put(bits == 32 ? std::uint64_t{std::bit_cast<std::uint32_t>(static_cast<float>(x))}
                       : std::bit_cast<std::uint64_t>(x),
            static_cast<int>(width));
    text_file(path, out);
}
// IO-10: a stereo float WAV with the header FFmpeg writes to a pipe: an
// extensible format chunk, its LIST chunk naming the writer, and RIFF and
// data sizes it could not go back to fill in. Frame n holds (n + 1) / 128
// in the first channel and the negative of that in the second.
void piped_float_layout(const fs::path& path, std::size_t frames) {
    std::string out = "RIFF";
    const auto put = [&](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            out += static_cast<char>((value >> (8 * i)) & 0xffU);
    };
    put(0xffffffff, 4);
    out += "WAVEfmt ";
    put(40, 4);
    put(0xfffe, 2); // WAVE_FORMAT_EXTENSIBLE
    put(2, 2);
    put(48000, 4);
    put(48000 * 8, 4);
    put(8, 2);
    put(32, 2);
    put(22, 2); // The extension's size.
    put(32, 2); // Valid bits.
    put(3, 4);  // Front left and right.
    out += "\x03\x00\x00\x00\x00\x00\x10\x00\x80\x00\x00\xaa\x00\x38\x9b\x71"s; // IEEE float
    out += "LIST";
    put(26, 4);
    out += "INFOISFT";
    put(14, 4);
    out += "Lavf60.16.100\0"s;
    out += "data";
    put(0xffffffff, 4);
    for (std::size_t n = 0; n < frames; ++n) {
        const auto x = static_cast<float>(n + 1) / 128;
        put(std::bit_cast<std::uint32_t>(x), 4);
        put(std::bit_cast<std::uint32_t>(-x), 4);
    }
    text_file(path, out);
}
void sound_file(const fs::path& path, AudioInfo info, OutputEncoding encoding) {
    AudioWriter writer(path, info, encoding);
    writer.write(samples(info.channels, 1000));
    writer.close();
}
// The largest difference between two loads, in units of the last place of
// the larger magnitude; throws when anything but the samples differ.
double compare(const Configuration& a, const Configuration& b, const std::string& what) {
    require(a.sample_rate == b.sample_rate && a.input_channels == b.input_channels &&
                a.output_channels == b.output_channels && a.input_delays == b.input_delays &&
                a.output_delays == b.output_delays && a.paths.size() == b.paths.size(),
            what + ": the readers disagree about the configuration");
    double worst = 0;
    for (std::size_t i = 0; i < a.paths.size(); ++i) {
        const auto &x = a.paths[i], &y = b.paths[i];
        require(x.impulse.size() == y.impulse.size(),
                what + ": path " + std::to_string(i) + " has " + std::to_string(x.impulse.size()) +
                    " samples from libsndfile, " + std::to_string(y.impulse.size()) +
                    " from the reader under test");
        for (std::size_t n = 0; n < x.impulse.size(); ++n) {
            const auto p = x.impulse[n], q = y.impulse[n];
            if (p == q)
                continue;
            const auto ulp = std::nextafter(std::max(std::fabs(p), std::fabs(q)), 2.0f) -
                             std::max(std::fabs(p), std::fabs(q));
            worst = std::max(worst, double(std::fabs(p - q)) / ulp);
        }
    }
    return worst;
}
Configuration load(const fs::path& path, const detail::SoundFiles& files) {
    return detail::load_configuration(path, {}, files);
}
// The diagnostic code of a refused file, or empty when it loads.
std::string refusal(const fs::path& path, const detail::SoundFiles& files) {
    try {
        load(path, files);
    } catch (const detail::ConfigurationError& e) {
        return e.code();
    } catch (const std::exception& e) {
        return std::string("other: ") + e.what();
    }
    return "";
}

// What a reader makes of a file, for the log: the frames of its first
// channel, or how it is refused.
std::string outcome(const fs::path& path, const detail::SoundFiles& files) {
    try {
        const auto loaded = load(path, files);
        return std::to_string(loaded.paths.empty() ? 0 : loaded.paths[0].impulse.size()) +
               " frames";
    } catch (const detail::ConfigurationError& e) {
        return "refused as "s + e.code();
    } catch (const std::exception& e) {
        return "failed: "s + e.what();
    }
}

void run(const fs::path& dir) {
    const auto& reference = detail::libsndfile_files();
    const auto& reader = under_test();
    struct Case {
        const char* name;
        OutputEncoding encoding;
        double tolerance; // In units of the last place.
    };
    const std::vector<Case> cases{
        {"pcm16.wav", {Container::wav, SampleType::pcm16}, 0},
        {"pcm24.wav", {Container::wav, SampleType::pcm24}, 0},
        // A 32-bit integer has more bits than a float; both readers round,
        // perhaps differently at a tie.
        {"pcm32.wav", {Container::wav, SampleType::pcm32}, 1},
        {"float.wav", {Container::wav, SampleType::float32}, 0},
        {"double.wav", {Container::wav, SampleType::float64}, 0},
        {"pcm16.aiff", {Container::aiff, SampleType::pcm16}, 0},
        {"pcm24.aiff", {Container::aiff, SampleType::pcm24}, 0},
        {"float.caf", {Container::caf, SampleType::float32}, 0},
        {"pcm24.caf", {Container::caf, SampleType::pcm24}, 0},
        {"pcm24.w64", {Container::w64, SampleType::pcm24}, 0},
        {"float.rf64", {Container::rf64, SampleType::float32}, 0},
        {"pcm16.flac", {Container::flac, SampleType::pcm16}, 0},
        {"pcm24.flac", {Container::flac, SampleType::pcm24}, 0},
    };
    for (const auto& c : cases) {
        if (!available(c.encoding.container))
            continue; // A libsndfile without FLAC cannot write the fixture.
        const auto path = dir / c.name;
        sound_file(path, {48000, 3}, c.encoding);
        const auto worst = compare(load(path, reference), load(path, reader), c.name);
        std::cout << c.name << ": worst difference " << worst << " ulp\n";
        require(worst <= c.tolerance, std::string(c.name) + ": the readers' samples differ by " +
                                          std::to_string(worst) + " ulp");
    }

    // IO-10 and IO-11: layouts that break RIFF's rules, which both readers
    // take: a last chunk of odd length without its pad byte (Python's wave
    // module), and sizes a writer could not fill in (FFmpeg writing to a
    // pipe). AudioToolbox, left to open an unsized file itself, read 15 bytes
    // of mono 24-bit audio as four frames and 18 as five (PR #176), so the
    // reader shows it such a file with its sizes filled in; these are those
    // lengths, 12 bytes, a real data size (even and odd) under an unfilled
    // RIFF size, and the header FFmpeg writes, over 7 frames and over
    // 100,000 (every other one is read in a single call; this one takes
    // reads that start past the header). The same layouts cut short are
    // refused by both: a RIFF size that counts a pad byte the file lacks,
    // and an unsized file cut off inside a frame. So are two unsized files
    // that Convolver's own check passes and no reader can decode: one whose
    // format tag nothing knows, and one with no format chunk (which
    // AudioToolbox opens, giving no rate: the reader's own check refuses it).
    constexpr std::uint32_t unknown_size = 0xffffffff;
    text_file(dir / "unpadded.wav", convolver::test::pcm24_layout(5, 36 + 15, 15, ""));
    text_file(dir / "unsized.wav",
              convolver::test::pcm24_layout(4, unknown_size, unknown_size, ""));
    text_file(dir / "unsized-odd.wav",
              convolver::test::pcm24_layout(5, unknown_size, unknown_size, ""));
    text_file(dir / "unsized-18.wav",
              convolver::test::pcm24_layout(6, unknown_size, unknown_size, ""));
    text_file(dir / "unsized-riff.wav",
              convolver::test::pcm24_layout(4, unknown_size, 12, "LIST\4\0\0\0INFO"s));
    text_file(dir / "unsized-riff-odd.wav", convolver::test::pcm24_layout(5, unknown_size, 15, ""));
    piped_float_layout(dir / "piped-float.wav", 7);
    piped_float_layout(dir / "piped-long.wav", 100000);
    text_file(dir / "counted-pad.wav", convolver::test::pcm24_layout(5, 36 + 16, 15, ""));
    text_file(dir / "unsized-cut.wav",
              convolver::test::pcm24_layout(4, unknown_size, unknown_size, ""));
    fs::resize_file(dir / "unsized-cut.wav", fs::file_size(dir / "unsized-cut.wav") - 2);
    {
        std::ifstream whole(dir / "unsized.wav", std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(whole)), {});
        bytes[20] = bytes[21] = '\x77'; // The format tag, at the WAV header's offset 20.
        text_file(dir / "unsized-unknown.wav", bytes);
        text_file(dir / "unsized-no-format.wav",
                  bytes.substr(0, 12) + bytes.substr(36)); // 'data' follows 'WAVE'.
    }
    struct Layout {
        const char* name;
        std::size_t channels, frames; // No frames: refused.
    };
    const Layout layouts[] = {
        {"unpadded.wav", 1, 5},    {"unsized.wav", 1, 4},         {"unsized-odd.wav", 1, 5},
        {"unsized-18.wav", 1, 6},  {"unsized-riff.wav", 1, 4},    {"unsized-riff-odd.wav", 1, 5},
        {"piped-float.wav", 2, 7}, {"piped-long.wav", 2, 100000}, {"counted-pad.wav", 1, 0},
        {"unsized-cut.wav", 1, 0}, {"unsized-unknown.wav", 1, 0}, {"unsized-no-format.wav", 1, 0},
    };
    // What each reader makes of every layout, printed before anything is
    // required, so that one failed run shows them all.
    for (const auto& layout : layouts)
        std::cout << layout.name << ": libsndfile " << outcome(dir / layout.name, reference)
                  << ", AudioToolbox " << outcome(dir / layout.name, reader) << '\n';
    for (const auto& layout : layouts) {
        const std::string name = layout.name;
        if (!layout.frames) {
            const auto expected = refusal(dir / name, reference);
            const auto got = refusal(dir / name, reader);
            require(!expected.empty() && expected == got,
                    name + ": libsndfile refuses it as '" + expected +
                        "', the reader under test as '" + got + "'");
            continue;
        }
        const auto from_reader = load(dir / name, reader);
        require(compare(load(dir / name, reference), from_reader, name) == 0,
                name + ": the readers' samples differ");
        // The last frame holds (frames) / 128, negated in a second channel.
        const auto last = static_cast<float>(layout.frames) / 128;
        bool whole = from_reader.paths.size() == layout.channels;
        for (std::size_t c = 0; whole && c < layout.channels; ++c)
            whole = from_reader.paths[c].impulse.size() == layout.frames &&
                    from_reader.paths[c].impulse.back() == (c ? -last : last);
        require(whole, name + ": every frame is read, to the last one");
    }

    // A configuration naming a WAV and a headerless float filter, and a .pcm
    // that is really a WAV (read through its header by both).
    sound_file(dir / "left.wav", {44100, 1}, {Container::wav, SampleType::pcm24});
    {
        const auto mono = samples(1, 777);
        std::ofstream raw(dir / "right.pcm", std::ios::binary);
        for (const auto x : mono) {
            const auto bits = std::bit_cast<std::uint32_t>(x);
            for (int b = 0; b < 4; ++b)
                raw.put(static_cast<char>((bits >> (8 * b)) & 0xffU));
        }
    }
    sound_file(dir / "header.pcm", {44100, 1}, {Container::wav, SampleType::pcm16});
    text_file(dir / "filter.cfg", "44100 2 2 0\n0 0\n0 0\n"
                                  "left.wav\n0\n0\n0\n"
                                  "right.pcm\n0\n1\n1\n"
                                  "header.pcm\n0\n0\n1\n");
    std::vector<fs::path> raw_reference, raw_tested;
    const auto from_reference = detail::load_configuration(dir / "filter.cfg", {}, reference,
                                                           {.raw_filters = &raw_reference});
    const auto from_reader =
        detail::load_configuration(dir / "filter.cfg", {}, reader, {.raw_filters = &raw_tested});
    require(compare(from_reference, from_reader, "filter.cfg") == 0,
            "filter.cfg: the readers' samples differ");
    require(raw_reference == raw_tested && raw_tested.size() == 1 &&
                raw_tested[0].filename() == "right.pcm",
            "filter.cfg: only right.pcm is a raw filter, for both readers");
    require(from_reader.paths[1].impulse.size() == 777 &&
                from_reader.paths[2].impulse.size() == 1000,
            "filter.cfg: the raw filter and the WAV named .pcm keep their lengths");
    // The same through a configuration list, choosing by rate.
    text_file(dir / "list.txt", "pcm16.wav\nfilter.cfg\n");
    require(compare(detail::load_configuration(dir / "list.txt", {44100, 2, 2}, reference),
                    detail::load_configuration(dir / "list.txt", {44100, 2, 2}, reader),
                    "list.txt") == 0,
            "list.txt: the readers chose or read differently");

    // PERF-75: the first failed AudioToolbox probe of a text document
    // can take longer than the whole load budget. Observe calls, not time.
    fs::copy_file(dir / "left.wav", dir / "audio.cfg");
    text_file(dir / "chain.TXT", "filter.cfg\naudio.cfg\n");
    auto sources = detail::Resolver::from(reader);
    std::vector<fs::path> probes;
    sources.open_audio = [&, open = sources.open_audio](const fs::path& file) {
        probes.push_back(file.filename());
        return open(file);
    };
    int documents = 0, sounds = 0;
    detail::Resolver resolver(
        [&](const detail::Resolver::Leaf& leaf) {
            if (leaf.audio)
                ++sounds;
            else
                ++documents;
            return false;
        },
        {}, {}, std::move(sources));
    resolver.run(dir / "chain.TXT");
    require(documents == 1 && sounds == 1 && probes == std::vector<fs::path>{"audio.cfg"},
            "only the disguised WAV reaches the audio reader, not the list or configuration");

    // An unrecognised header does not make binary data a text list.
    text_file(dir / "binary.txt", "file\0data"s);
    probes.clear();
    try {
        resolver.run(dir / "binary.txt");
    } catch (const detail::ConfigurationError&) {
        // Neither reader accepts this file.
    }
    require(probes == std::vector<fs::path>{"binary.txt"},
            "a binary file without a known marker still reaches the audio reader");
    // Nor does text over the bound (docs/develop/load-timing.md), nor a
    // configuration that is not UTF-8: each still gets its audio probe.
    std::string long_list;
    while (long_list.size() <= detail::max_text_bytes)
        long_list += "filter.cfg\n";
    text_file(dir / "long.txt", long_list);
    text_file(dir / "latin1.cfg", "44100 1 1 0\n0\n0\ncaf\xe9.wav\n0\n0\n0\n");
    for (const auto* name : {"long.txt", "latin1.cfg"}) {
        probes.clear();
        try {
            resolver.run(dir / name);
        } catch (const detail::ConfigurationError&) {
            // long.txt is refused; latin1.cfg may be, here or when its IR is read.
        }
        require(probes == std::vector<fs::path>{name},
                std::string(name) + " still reaches the audio reader");
    }

    // Refusals: the same diagnostic codes from both readers.
    text_file(dir / "missing.cfg", "44100 1 1 0\n0\n0\nnot-there.wav\n0\n0\n0\n");
    {
        std::ifstream whole(dir / "pcm16.wav", std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(whole)), {});
        text_file(dir / "truncated.wav", bytes.substr(0, bytes.size() - 100));
        text_file(dir / "damaged.wav", "RIFF\x24\0\0\0WAVEjunk"s);
    }
    text_file(dir / "short.pcm", "abc");
    text_file(dir / "short.cfg", "44100 1 1 0\n0\n0\nshort.pcm\n0\n0\n0\n");
    text_file(dir / "rate.cfg", "44100 1 1 0\n0\n0\npcm16.wav\n0\n0\n0\n");
    // Nonfinite samples, stored or made by converting a double too large
    // for a float (the fourth review: a reader that clamped would load it).
    float_wav(dir / "nan.wav", {0.5, std::nan(""), 0.25}, 32);
    float_wav(dir / "huge.wav", {0.5, 1e300, 0.25}, 64);
    // A headerless filter chosen directly rather than named in a .cfg: no
    // reader may take its samples for some other format (the fourth review).
    // The bytes start like an MPEG frame, the case AudioToolbox could guess.
    {
        std::string raw = "\xff\xfb\x90\x64"s;
        for (const auto x : samples(1, 4096))
            for (int b = 0; b < 4; ++b)
                raw += static_cast<char>((std::bit_cast<std::uint32_t>(x) >> (8 * b)) & 0xffU);
        text_file(dir / "direct.pcm", raw);
    }
    for (const auto* name : {"missing.cfg", "truncated.wav", "damaged.wav", "short.cfg", "rate.cfg",
                             "nan.wav", "huge.wav", "direct.pcm"}) {
        const auto expected = refusal(dir / name, reference);
        const auto got = refusal(dir / name, reader);
        std::cout << name << ": refused as " << got << '\n';
        require(!expected.empty() && expected == got,
                std::string(name) + ": libsndfile refuses it as '" + expected +
                    "', the reader under test as '" + got + "'");
    }
    // IO-12 (jrp's review of ca12f773): extensible Wave64 files give their
    // own samples through both readers, whatever AudioToolbox or libsndfile
    // would make of the float ones, and both refuse the same files.
    for (const auto& c : convolver::test::wave64_files(dir)) {
        const std::string name = c.name;
        std::cout << name << ": libsndfile " << outcome(dir / name, reference) << ", AudioToolbox "
                  << outcome(dir / name, reader) << '\n';
        if (c.expected.empty()) {
            const auto expected = refusal(dir / name, reference);
            const auto got = refusal(dir / name, reader);
            require(!expected.empty() && expected == got,
                    name + ": libsndfile refuses it as '" + expected +
                        "', the reader under test as '" + got + "'");
            continue;
        }
        const auto decoded = load(dir / name, reader);
        require(compare(load(dir / name, reference), decoded, name) == 0,
                name + ": the readers' samples differ");
        require(decoded.paths.size() == c.channels, name + ": the wrong channels");
        for (std::size_t ch = 0; ch < c.channels; ++ch)
            require(decoded.paths[ch].impulse == c.expected[ch],
                    name + ": channel " + std::to_string(ch + 1) + " is not its own samples");
    }
    // EDGE-16 (review of PR #307): the Audio Unit's reader answers the
    // B-format marking itself (SoundFile::ambisonic()), so a marked file is
    // never true stereo through it either. AudioToolbox may refuse some of
    // these files outright; what must not happen is a load on two channels.
    for (const auto& name : convolver::test::b_format_files(dir)) {
        const ConfigurationSelection stereo{48000, 2, 0};
        std::string got;
        try {
            detail::load_configuration(dir / name, stereo, reader);
        } catch (const detail::ConfigurationError& e) {
            got = e.code();
        } catch (const std::exception& e) {
            got = std::string("other: ") + e.what();
        }
        std::cout << name << " on two channels: AudioToolbox "
                  << (got.empty() ? "loads it" : "refuses it as " + got)
                  << "; as it is: " << outcome(dir / name, reader) << '\n';
        require(!got.empty(), name + " plays as true stereo through AudioToolbox");
    }
    // A file refused after it was opened is closed again (jrp's review: each
    // refused filter left a descriptor open). Twenty refusals of a WAV whose
    // header claims 800 kHz, counting the descriptors open before and after;
    // then the same without sizes, which the reader opens another way, an
    // unsized file that AudioToolbox itself refuses when opened that way
    // (its format tag is unknown), and twenty loads of an unsized file that
    // is read.
    for (const auto* name : {"pcm16.wav", "unsized.wav"}) {
        std::ifstream whole(dir / name, std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(whole)), {});
        const std::uint32_t rate = 800000; // Little-endian, at the WAV header's offset 24.
        for (std::size_t b = 0; b < 4; ++b)
            bytes[24 + b] = static_cast<char>((rate >> (8 * b)) & 0xffU);
        text_file(dir / (name == "pcm16.wav"s ? "fast.wav" : "fast-unsized.wav"), bytes);
    }
    const auto open_descriptors = [] {
        std::size_t n = 0;
        for ([[maybe_unused]] const auto& entry : fs::directory_iterator("/dev/fd"))
            ++n;
        return n;
    };
    const auto before = open_descriptors();
    for (int i = 0; i < 20; ++i) {
        for (const std::string name : {"fast.wav", "fast-unsized.wav"}) {
            std::string message;
            try {
                reader.open(dir / name);
            } catch (const std::exception& e) {
                message = e.what();
            }
            // The rate is checked after the file is opened, the path that
            // leaked; DIAG-29: with a Cause and Fix.
            const bool after_opening = message.find("800000") != std::string::npos &&
                                       message.find("\nCause: ") != std::string::npos &&
                                       message.find("\nFix: ") != std::string::npos;
            require(after_opening,
                    name + " is refused for its rate, after it was opened: '" + message + "'");
        }
        std::string message;
        Advice advice;
        try {
            reader.open(dir / "unsized-unknown.wav");
        } catch (const std::exception& e) {
            message = e.what();
            advice = detail::advice_of(e);
        }
        if (i == 0)
            std::cout << "unsized-unknown.wav: " << message << '\n';
        // The message a status from AudioToolbox gets, not one of the reader's
        // own checks; DIAG-29: with a Cause that keeps the code, and a Fix.
        require(message.find("cannot open sound file") != std::string::npos &&
                    advice.cause.find("Core Audio error") != std::string::npos &&
                    !advice.fix.empty(),
                "unsized-unknown.wav is refused by AudioToolbox: '" + message + "'");
        require(load(dir / "unsized.wav", reader).paths.size() == 1, "unsized.wav loads again");
    }
    const auto after = open_descriptors();
    std::cout << "fast.wav, fast-unsized.wav and unsized-unknown.wav: refused 20 times, "
                 "unsized.wav: read 20 times, open descriptors "
              << before << " then " << after << '\n';
    require(after <= before, "refused files leave descriptors open: " + std::to_string(before) +
                                 " before, " + std::to_string(after) + " after");
    // The reader's own message names the missing file.
    try {
        load(dir / "missing.cfg", reader);
    } catch (const std::exception& e) {
        require(std::string(e.what()).find("not-there.wav") != std::string::npos,
                std::string("the missing filter is named: ") + e.what());
    }
    // DIAG-29: the reader's own refusals say what happened with a Cause and
    // Fix, as the libsndfile reader's do: a missing file, a folder, and a
    // file macOS does not recognise as sound.
    text_file(dir / "notes.wav", "These are not samples.\n");
    for (const auto& [name, cause] :
         {std::pair{"not-there.wav", "There is no file at that path."}, std::pair{"", "not a file"},
          std::pair{"notes.wav", "Core Audio error"}}) {
        Advice advice;
        try {
            reader.open(dir / name);
        } catch (const std::exception& e) {
            advice = detail::advice_of(e);
        }
        std::cout << (*name ? name : "the folder") << ": " << detail::advice_line(advice) << '\n';
        require(advice.problem.starts_with("cannot open sound file ") &&
                    advice.cause.find(cause) != std::string::npos && !advice.fix.empty(),
                std::string(*name ? name : "the folder") +
                    ": refused with a Cause and Fix: " + detail::advice_line(advice));
    }
}
} // namespace

int main() {
    fs::path dir;
    try {
        dir = ::convolver::test::create_temp_folder("convolver-audio-toolbox");
        run(dir);
        fs::remove_all(dir);
        std::cout << "sound-file reader tests passed\n";
    } catch (const std::exception& e) {
        std::error_code ec;
        fs::remove_all(dir, ec);
        std::cerr << e.what() << '\n';
        return 1;
    }
}
