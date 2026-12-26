// SPDX-License-Identifier: GPL-2.0-or-later
#include "advice.hpp"
#include "allocation_countdown.hpp"
#include "audio_output.hpp"
#include "b_format.hpp"
#include "bytes.hpp"
#include "cases.hpp"
#include "config_parse.hpp"
#include "convolver/io.hpp"
#include "require.hpp"
#include "riff_wave.hpp"
#include "sound_files.hpp"
#include "temp_path.hpp"
#include "utf8.hpp"
#include "wave64.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <limits>
#include <new>
#include <optional>
#include <sndfile.h>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using convolver::test::allocations_left;
void* operator new(std::size_t n) {
    convolver::test::count_allocation();
    if (auto p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc();
}
// GCC warns that free() here mismatches the operator new above once this
// delete is inlined; both use malloc's heap, so the pair matches.
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
void operator delete(void* p) noexcept {
    std::free(p);
}
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic pop
#endif
#include "replaced_allocation.hpp"

namespace fs = std::filesystem;
using namespace convolver;
// PERF-44: how many sound files the counting reader has opened.
std::size_t sound_files_opened = 0;
std::unique_ptr<detail::SoundFile> counted_open(const fs::path& path) {
    ++sound_files_opened;
    return detail::libsndfile_files().open(path);
}
// IO-18: the encodings the tests write most, which the removed OutputFormat
// names stood for.
constexpr OutputEncoding wav_float{Container::wav, SampleType::float32};
constexpr OutputEncoding wav_pcm8{Container::wav, SampleType::pcm8};
constexpr OutputEncoding wav_pcm16{Container::wav, SampleType::pcm16};
constexpr OutputEncoding wav_pcm24{Container::wav, SampleType::pcm24};
constexpr OutputEncoding wav_pcm32{Container::wav, SampleType::pcm32};
constexpr OutputEncoding raw_float{Container::raw, SampleType::float32};
// 16-bit samples from Quantizer, as the removed Pcm16Quantizer gave them.
class Pcm16 {
  public:
    Pcm16(std::size_t channels, QuantizationOptions options = {})
        : quantizer_(channels, 16, options) {}
    void quantize(std::span<const float> in, std::span<std::int16_t> out) {
        std::vector<std::int32_t> wide(in.size());
        quantizer_.quantize(in, wide);
        std::transform(wide.begin(), wide.end(), out.begin(),
                       [](std::int32_t v) { return static_cast<std::int16_t>(v); });
    }
    void reset() noexcept {
        quantizer_.reset();
    }

  private:
    Quantizer quantizer_;
};
using ::convolver::test::require;
template <class F> void rejects(F f) {
    bool threw = false;
    try {
        f();
    } catch (const std::exception&) {
        threw = true;
    }
    require(threw, "expected rejection");
}
void text_file(const fs::path& p, const std::string& s) {
    std::ofstream f(p);
    f << s;
    if (!f)
        throw std::runtime_error("fixture write failed");
}
void wave(const fs::path& p, int rate, std::size_t channels, std::vector<float> samples) {
    AudioWriter w(p, {rate, channels}, wav_float);
    w.write(samples);
    w.close();
}
// Two configurations equal in every stored value.
bool same_configuration(const Configuration& a, const Configuration& b) {
    const auto same_routes = [](const std::vector<Route>& x, const std::vector<Route>& y) {
        return std::equal(x.begin(), x.end(), y.begin(), y.end(),
                          [](const Route& p, const Route& q) {
                              return p.channel == q.channel && p.gain == q.gain;
                          });
    };
    return a.sample_rate == b.sample_rate && a.input_channels == b.input_channels &&
           a.output_channels == b.output_channels && a.channel_mask == b.channel_mask &&
           a.input_delays == b.input_delays && a.output_delays == b.output_delays &&
           std::equal(a.paths.begin(), a.paths.end(), b.paths.begin(), b.paths.end(),
                      [&](const FilterPath& x, const FilterPath& y) {
                          return x.impulse == y.impulse && same_routes(x.inputs, y.inputs) &&
                                 same_routes(x.outputs, y.outputs);
                      });
}
#ifndef _WIN32
struct Redirect {
    int fd, saved;
    Redirect(int target, int source) : fd(target), saved(dup(target)) {
        require(saved >= 0 && dup2(source, target) >= 0, "redirect descriptor");
    }
    ~Redirect() {
        dup2(saved, fd);
        close(saved);
    }
};
void descriptor_tests() {
    const std::string bytes("\0\0\x80\x3f\0\0\0\xbf", 8);
    for (const auto length : {8u, 7u, 5u}) {
        int fds[2];
        require(pipe(fds) == 0, "create input pipe");
        require(write(fds[1], bytes.data(), length) == length, "fill input pipe");
        close(fds[1]);
        {
            Redirect redirect(0, fds[0]);
            close(fds[0]);
            AudioReader r("-", RawSpec{48000, 2});
            std::vector<float> x(8);
            if (length == 8) {
                require(r.read(x) == 1 && x[0] == 1 && x[1] == -.5f, "RAW pipe read");
                require(r.read(x) == 0, "RAW pipe EOF");
            } else
                rejects([&] { r.read(x); });
            r.close();
            require(fcntl(0, F_GETFD) >= 0, "reader must not close stdin");
        }
    }
    int fds[2];
    require(pipe(fds) == 0, "create output pipe");
    {
        Redirect redirect(1, fds[1]);
        close(fds[1]);
        AudioWriter w("-", {48000, 2}, raw_float);
        std::vector<float> x{1, -.5f};
        w.write(x);
        w.close();
        require(fcntl(1, F_GETFD) >= 0, "writer must not close stdout");
    }
    char buffer[20]{};
    const auto count = read(fds[0], buffer, sizeof buffer);
    close(fds[0]);
    require(count == 8 && std::string(buffer, 8) == bytes, "RAW pipe bytes");
    require(pipe(fds) == 0, "create fragmented input pipe");
    const auto child = fork();
    require(child >= 0, "fork fragmented writer");
    if (!child) {
        close(fds[0]);
        for (const auto byte : bytes) {
            if (write(fds[1], &byte, 1) != 1)
                _exit(1);
            usleep(1000);
        }
        close(fds[1]);
        _exit(0);
    }
    close(fds[1]);
    {
        Redirect redirect(0, fds[0]);
        close(fds[0]);
        AudioReader r("-", RawSpec{48000, 2});
        std::vector<float> x(8);
        require(r.read(x) == 1 && x[0] == 1 && x[1] == -.5f, "fragmented RAW pipe read");
        r.close();
    }
    int status = 0;
    require(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0,
            "fragmented writer exit");
    require(pipe(fds) == 0, "create broken output pipe");
    close(fds[0]);
    const auto previous = std::signal(SIGPIPE, SIG_IGN);
    {
        Redirect redirect(1, fds[1]);
        close(fds[1]);
        rejects([&] {
            AudioWriter w("-", {48000, 1}, raw_float);
            std::vector<float> x{1};
            w.write(x);
            w.close();
        });
    }
    std::signal(SIGPIPE, previous);
}
#endif
// The fmt chunk of a RIFF/WAVE file, parsed without libsndfile.
struct WaveFormat {
    unsigned tag = 0, channels = 0, bits = 0, sub_format = 0;
    std::optional<std::uint32_t> mask;
};
WaveFormat wave_format(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(f)), {});
    const auto u = [&](std::size_t at, int n) {
        std::uint32_t v = 0;
        for (int i = n - 1; i >= 0; --i)
            v = v << 8 | static_cast<unsigned char>(bytes.at(at + static_cast<std::size_t>(i)));
        return v;
    };
    require((bytes.compare(0, 4, "RIFF") == 0 || bytes.compare(0, 4, "RF64") == 0) &&
                bytes.compare(8, 4, "WAVE") == 0,
            "RIFF or RF64 header");
    for (std::size_t at = 12; at + 8 <= bytes.size();) {
        const auto length = u(at + 4, 4);
        if (bytes.compare(at, 4, "fmt ") == 0) {
            WaveFormat w;
            w.tag = u(at + 8, 2);
            w.channels = u(at + 10, 2);
            w.bits = u(at + 22, 2);
            if (w.tag == 0xfffe) {
                require(length >= 40 && u(at + 24, 2) == 22, "extensible fmt size");
                w.mask = u(at + 28, 4);
                w.sub_format = u(at + 32, 2);
            }
            return w;
        }
        at += 8 + length + (length & 1);
    }
    throw std::runtime_error("no fmt chunk");
}
// Opt-in speaker masks: exact dwChannelMask in the header, samples in channel order.
void speaker_tests(const fs::path& dir) {
    struct Case {
        std::size_t channels;
        std::uint32_t mask;
        OutputEncoding format;
        unsigned tag, bits;
    };
    constexpr auto wav = Container::wav, rf64 = Container::rf64;
    // IO-5: RF64 carries any mask too, in its own WAVE_FORMAT_EXTENSIBLE header.
    for (const auto& c : {Case{2, 0x3, {wav, SampleType::float32}, 3, 32},
                          Case{2, 0x3, {wav, SampleType::pcm16}, 1, 16},
                          Case{6, 0x3f, {wav, SampleType::float32}, 3, 32},
                          Case{6, 0x3f, {wav, SampleType::pcm24}, 1, 24},
                          Case{4, 0x603, {wav, SampleType::pcm32}, 1, 32},
                          Case{1, 0x20000, {wav, SampleType::float32}, 3, 32},
                          Case{18, 0x3ffff, {wav, SampleType::float32}, 3, 32},
                          Case{1, 0x4, {rf64, SampleType::pcm16}, 1, 16},
                          Case{6, 0x60f, {rf64, SampleType::pcm24}, 1, 24},
                          Case{8, 0x63f, {rf64, SampleType::float32}, 3, 32},
                          Case{18, 0x3ffff, {rf64, SampleType::float64}, 3, 64}}) {
        const auto out = dir / ("speakers-" + std::to_string(c.channels) + "-" +
                                std::to_string(static_cast<int>(c.format.container)) + "-" +
                                std::to_string(static_cast<int>(c.format.sample)) + ".wav");
        // Two frames per channel: an impulse identifying the channel, then its negation.
        std::vector<float> samples;
        for (int frame = 0; frame < 2; ++frame)
            for (std::size_t ch = 0; ch < c.channels; ++ch)
                samples.push_back((frame ? -1.f : 1.f) * static_cast<float>(ch + 1) / 8);
        {
            AudioWriter w(out, {48000, c.channels}, c.format, {}, {c.mask});
            w.write(samples);
            w.close();
        }
        const auto fmt = wave_format(out);
        require(fmt.tag == 0xfffe && fmt.mask == c.mask && fmt.sub_format == c.tag &&
                    fmt.bits == c.bits && fmt.channels == c.channels,
                "WAVE_FORMAT_EXTENSIBLE header carries the exact channel mask");
        AudioReader r(out);
        std::vector<float> back(samples.size());
        require(r.info().channels == c.channels && r.read(back) == 2 && back == samples,
                "speaker-labelled samples keep their channel order");
    }
    // Zero leaves the speakers unspecified: the same file as without metadata.
    const std::vector<float> stereo{.5f, -.25f};
    const auto plain = dir / "speakers-default.wav", zero = dir / "speakers-zero.wav";
    for (const auto& [path, metadata] :
         {std::pair{plain, OutputMetadata{}}, std::pair{zero, OutputMetadata{0}}}) {
        AudioWriter w(path, {48000, 2}, wav_float, {}, metadata);
        w.write(stereo);
        w.close();
    }
    // libsndfile stamps float WAVs' PEAK chunk with the current time, so two
    // writes either side of a second boundary differ there; ignore that field.
    const auto bytes = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        std::string data((std::istreambuf_iterator<char>(f)), {});
        if (const auto peak = data.find("PEAK");
            peak != std::string::npos && peak + 16 <= data.size())
            data.replace(peak + 12, 4, 4, '\0'); // ID, size, version, then timestamp.
        return data;
    };
    require(bytes(plain) == bytes(zero) && wave_format(zero).tag == 3 && !wave_format(zero).mask,
            "a zero mask writes the unchanged plain WAV");
    // Exercise libsndfile's own rejection, after our WAVE mask validation.
    // The released library accepts every WAVE speaker we expose, but rejects
    // a map containing its INVALID channel. Use the writer's open path directly.
    for (const bool existing : {false, true}) {
        const auto out = dir / "speakers-lib-reject.wav";
        if (existing)
            std::ofstream(out, std::ios::binary) << "original";
        SF_INFO info{};
        info.samplerate = 48000;
        info.channels = 1;
        info.format = SF_FORMAT_WAVEX | SF_FORMAT_PCM_16;
        std::array<int, 1> map{SF_CHANNEL_MAP_INVALID};
        bool refused = false;
        try {
            sf_close(convolver::detail::open_audio_output(out, info, map));
        } catch (const std::runtime_error& e) {
            refused = std::string(e.what()) == std::string(sf_version_string()) +
                                                   " cannot write this speaker map to " +
                                                   convolver::detail::utf8_string(out);
        }
        require(refused, "libsndfile's speaker map rejection names the destination");
        require(existing ? bytes(out) == "original" : !fs::exists(out),
                "a rejected libsndfile speaker map preserves the destination");
    }
    // Invalid explicit requests fail before the output exists.
    struct Bad {
        std::size_t channels;
        std::uint32_t mask;
        OutputEncoding format;
    };
    for (const auto& b : {Bad{6, 0x3, wav_float},        // too few speakers
                          Bad{2, 0x7, wav_pcm16},        // too many speakers
                          Bad{1, 0x40000, wav_float},    // unknown bit
                          Bad{1, 0x80000000, wav_float}, // SPEAKER_ALL
                          Bad{2, 0x3, raw_float}}) {     // RAW has no header
        const auto out = dir / "speakers-bad.wav";
        bool threw = false;
        try {
            AudioWriter(out, {48000, b.channels}, b.format, {}, {b.mask});
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        require(threw && !fs::exists(out), "invalid speaker mask rejected before opening");
    }
    // IO-5: libsndfile writes no labels in W64 or FLAC, and CAF and AIFF layouts
    // would turn WAVE's back speakers into surround ones read as side.
    for (const auto container :
         {Container::w64, Container::flac, Container::caf, Container::aiff}) {
        if (!available(container))
            continue; // A libsndfile without FLAC refuses FLAC output first.
        const auto out = dir / "speakers-container";
        std::string message;
        try {
            AudioWriter(out, {48000, 6}, {container, SampleType::pcm16}, {}, {0x3f});
        } catch (const std::invalid_argument& e) {
            message = e.what();
        }
        require(message.find("WAV or RF64") != std::string::npos && !fs::exists(out),
                "a speaker map in another container is refused before opening");
    }
}
std::vector<std::int16_t> pcm16_samples(const fs::path& p) {
    SF_INFO info{};
    SNDFILE* f = sf_open(p.string().c_str(), SFM_READ, &info);
    require(f && (info.format & SF_FORMAT_SUBMASK) == SF_FORMAT_PCM_16, "open PCM16 fixture");
    std::vector<std::int16_t> s(static_cast<std::size_t>(info.frames * info.channels));
    const auto got = sf_readf_short(f, s.data(), info.frames);
    sf_close(f);
    require(got == info.frames, "read PCM16 fixture");
    return s;
}
std::vector<std::int16_t> quantize(Dither dither, std::uint64_t seed, const std::vector<float>& x,
                                   std::size_t channels = 1) {
    Pcm16 q(channels, {dither, seed});
    std::vector<std::int16_t> y(x.size());
    q.quantize(x, y);
    return y;
}
// Error statistics in LSBs, measured independently of the convolution engine.
struct ErrorStats {
    double mean = 0, variance = 0, lag1 = 0, max_abs = 0;
};
ErrorStats error_stats(const std::vector<float>& x, const std::vector<std::int16_t>& y) {
    std::vector<double> e(x.size());
    ErrorStats s;
    for (std::size_t i = 0; i < x.size(); ++i) {
        e[i] = y[i] - static_cast<double>(x[i]) * 32768.0;
        s.mean += e[i];
        s.max_abs = std::max(s.max_abs, std::abs(e[i]));
    }
    s.mean /= static_cast<double>(e.size());
    double covariance = 0;
    for (std::size_t i = 0; i < e.size(); ++i) {
        s.variance += (e[i] - s.mean) * (e[i] - s.mean);
        if (i)
            covariance += (e[i] - s.mean) * (e[i - 1] - s.mean);
    }
    s.lag1 = covariance / s.variance;
    s.variance /= static_cast<double>(e.size());
    return s;
}
void dither_tests(const fs::path& dir) {
    // Plain rounding: nearest LSB, ties toward +infinity, symmetric clipping bounds.
    const std::vector<float> exact{0.4f / 32768,
                                   0.5f / 32768,
                                   0.6f / 32768,
                                   -0.4f / 32768,
                                   -0.5f / 32768,
                                   -0.6f / 32768,
                                   1.5f / 32768,
                                   -1.5f / 32768,
                                   1,
                                   -1,
                                   2,
                                   -2,
                                   0.999f,
                                   -0.999f,
                                   0};
    const std::vector<std::int16_t> expected{0,     1,      1,     0,      0,     -1,     2, -1,
                                             32767, -32768, 32767, -32768, 32735, -32735, 0};
    require(quantize(Dither::none, 0, exact) == expected, "PCM16 rounding policy");
    for (auto d : {Dither::rectangular, Dither::triangular, Dither::triangular_highpass}) {
        const auto y = quantize(d, 7, {2, -2, 1, -1, 1, -1});
        require(y[0] == 32767 && y[1] == -32768 && y[2] == 32767 && y[3] <= -32767 &&
                    y[4] >= 32766 && y[5] <= -32767,
                "dithered PCM16 clipping");
    }
    // Fixed seed-to-sample sequence across compilers, not just within one build.
    const std::vector<std::int16_t> triangular_expected{1, 0,  -1, -1, 0, 0, 0, 0,
                                                        0, -1, 1,  0,  0, 0, 0, 0};
    require(quantize(Dither::triangular, 42, std::vector<float>(16)) == triangular_expected,
            "triangular dither fixed sequence");
    // Determinism: seed-dependent, chunk-independent, reproducible after reset.
    std::vector<float> ramp(4096 * 3 + 6);
    for (std::size_t i = 0; i < ramp.size(); ++i)
        ramp[i] = 0.3f * std::sin(0.001f * static_cast<float>(i)) + 1e-5f;
    for (auto d : {Dither::rectangular, Dither::triangular, Dither::triangular_highpass}) {
        const auto whole = quantize(d, 42, ramp, 2);
        require(whole == quantize(d, 42, ramp, 2), "dither is reproducible");
        require(whole != quantize(d, 43, ramp, 2), "dither depends on seed");
        Pcm16 q(2, {d, 42});
        std::vector<std::int16_t> pieces(ramp.size());
        for (std::size_t offset = 0, step = 2; offset < ramp.size(); step = step * 3 % 998 + 2) {
            const auto n = std::min(step, ramp.size() - offset);
            q.quantize(std::span<const float>(ramp).subspan(offset, n),
                       std::span<std::int16_t>(pieces).subspan(offset, n));
            offset += n;
        }
        require(whole == pieces, "dither is independent of chunk boundaries");
        q.reset();
        q.quantize(ramp, pieces);
        require(whole == pieces, "reset restarts the dither sequence");
    }
    // A constant 0.25 LSB signal: plain rounding loses it (error -0.25 LSB); dither
    // keeps it on average. RPDF error power still depends on the signal (3/16 LSB^2
    // here); TPDF error power is 1/4 LSB^2 at every level. The high-pass TPDF has
    // lag-1 error correlation -1/3, that is (-1/12) / (1/4).
    const std::vector<float> quarter(200000, 0.25f / 32768);
    const auto plain = error_stats(quarter, quantize(Dither::none, 0, quarter));
    require(std::abs(plain.mean + 0.25) < 1e-9, "undithered rounding bias");
    const auto rpdf = error_stats(quarter, quantize(Dither::rectangular, 1, quarter));
    require(std::abs(rpdf.mean) < 0.01 && rpdf.max_abs <= 1.0 &&
                std::abs(rpdf.variance - 0.1875) < 0.01,
            "rectangular dither error statistics");
    const auto tpdf = error_stats(quarter, quantize(Dither::triangular, 1, quarter));
    require(std::abs(tpdf.mean) < 0.01 && tpdf.max_abs <= 1.5 &&
                std::abs(tpdf.variance - 0.25) < 0.01 && std::abs(tpdf.lag1) < 0.02,
            "triangular dither error statistics");
    const auto highpass = error_stats(quarter, quantize(Dither::triangular_highpass, 1, quarter));
    require(std::abs(highpass.mean) < 0.01 && highpass.max_abs <= 1.5 &&
                std::abs(highpass.variance - 0.25) < 0.01 &&
                std::abs(highpass.lag1 + 1. / 3) < 0.02,
            "high-pass triangular dither error statistics");
    // Error variance stays the same for other signal levels (no noise modulation).
    for (float level : {0.f, 0.5f, 0.75f, 100.125f}) {
        const std::vector<float> x(100000, level / 32768);
        const auto s = error_stats(x, quantize(Dither::triangular, 5, x));
        require(std::abs(s.mean) < 0.01 && std::abs(s.variance - 0.25) < 0.015,
                "triangular dither error is signal independent");
    }
    // The writer produces exactly the quantizer's samples, over several writes.
    const auto p = dir / "dither.wav";
    {
        AudioWriter w(p, {44100, 2}, wav_pcm16, {Dither::triangular, 9});
        w.write(std::span<const float>(ramp).first(10));
        w.write(std::span<const float>(ramp).subspan(10));
        w.close();
    }
    require(pcm16_samples(p) == quantize(Dither::triangular, 9, ramp, 2), "writer dither samples");
    {
        AudioWriter w(p, {44100, 2}, wav_pcm16);
        w.write(ramp);
        w.close();
    }
    require(pcm16_samples(p) == quantize(Dither::none, 0, ramp, 2), "writer default rounding");
    for (auto format : {wav_float, raw_float}) {
        rejects([&] { AudioWriter w(dir / "x.wav", {48000, 1}, format, {Dither::triangular}); });
        rejects([&] {
            AudioWriter w(dir / "x.wav", {48000, 1}, format, {{}, 0, NoiseShaping::simple});
        });
        rejects([&] { AudioWriter w(dir / "x.wav", {48000, 1}, format, {{}, 0, {}, 16}); });
    }
    rejects([&] { Pcm16 q(0); });
    rejects([&] { Pcm16 q(1, {static_cast<Dither>(99)}); });
}
// reset() is noexcept, so the constructor allocates everything: out of memory
// at any allocation of construction reaches the caller as std::bad_alloc, and
// reset() and quantize() allocate nothing (jrp's review of 0.4.43).
void quantizer_memory_tests() {
    const QuantizationOptions options{Dither::triangular_highpass, 11, NoiseShaping::sony_sbm};
    std::vector<float> x(64);
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] = 0.5f * std::sin(0.1f * static_cast<float>(i));
    std::vector<std::int32_t> expected(x.size()), first(x.size()), again(x.size());
    Quantizer(2, 24, options).quantize(x, expected);
    bool built = false;
    for (long allowed = 0; !built; ++allowed) {
        require(allowed < 100, "quantizer construction ends");
        std::optional<Quantizer> q;
        allocations_left = allowed;
        try {
            q.emplace(2, 24, options);
            built = true;
        } catch (const std::bad_alloc&) {
        }
        if (built) {
            allocations_left = 0;
            q->quantize(x, first);
            q->reset();
            q->quantize(x, again);
        }
        allocations_left = -1;
        require(!built || allowed > 0, "quantizer construction allocates");
    }
    require(first == expected && again == expected, "quantizer reset without allocation");
    // IO-22: a move takes the storage without allocating and leaves the
    // source writing zeros, rather than indexing storage it no longer has.
    static_assert(std::is_nothrow_move_constructible_v<Quantizer> &&
                  std::is_nothrow_move_assignable_v<Quantizer>);
    const std::vector<std::int32_t> zeros(x.size());
    Quantizer source(2, 24, options);
    allocations_left = 0;
    Quantizer moved(std::move(source));
    allocations_left = -1;
    std::vector<std::int32_t> from_source(x.size(), 1), from_moved(x.size());
    source.quantize(x, from_source); // NOLINT(bugprone-use-after-move): the point of the test.
    moved.quantize(x, from_moved);
    require(from_source == zeros && from_moved == expected && source.clipped(0) == 0,
            "a moved-from quantizer");
    Quantizer assigned(1, 16);
    assigned = std::move(moved);
    moved.reset(); // NOLINT(bugprone-use-after-move)
    std::fill(from_moved.begin(), from_moved.end(), 1);
    moved.quantize(x, from_moved);
    assigned.reset();
    assigned.quantize(x, from_source);
    require(from_moved == zeros && from_source == expected,
            "a moved-from quantizer after assignment");
    // Assigning a quantizer to one moved from makes it usable again.
    moved = Quantizer(2, 24, options);
    moved.quantize(x, from_moved);
    require(from_moved == expected, "a quantizer assigned after a move");
}
std::vector<std::int32_t> quantize_bits(unsigned bits, QuantizationOptions options,
                                        const std::vector<float>& x, std::size_t channels = 1) {
    Quantizer q(channels, bits, options);
    std::vector<std::int32_t> y(x.size());
    q.quantize(x, y);
    return y;
}
// Raw little-endian integer samples and format fields read without libsndfile.
struct WaveData {
    unsigned tag = 0, bits = 0, valid_bits = 0, channels = 0;
    std::uint32_t mask = 0;
    std::vector<std::int64_t> samples; // Container values; 8-bit is unsigned.
};
WaveData read_wave(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::vector<unsigned char> b((std::istreambuf_iterator<char>(f)), {});
    auto u16 = [&](std::size_t i) { return unsigned(b.at(i) | (b.at(i + 1) << 8)); };
    auto u32 = [&](std::size_t i) { return std::uint32_t(u16(i) | (u16(i + 2) << 16)); };
    require(b.size() > 12 && std::string(b.begin(), b.begin() + 4) == "RIFF", "RIFF header");
    WaveData w;
    for (std::size_t pos = 12; pos + 8 <= b.size();) {
        const std::string tag(b.begin() + static_cast<long>(pos),
                              b.begin() + static_cast<long>(pos) + 4);
        const auto length = u32(pos + 4);
        if (tag == "fmt ") {
            w.tag = u16(pos + 8);
            w.channels = u16(pos + 10);
            w.bits = w.valid_bits = u16(pos + 22);
            if (w.tag == 0xfffe) {
                w.valid_bits = u16(pos + 26);
                w.mask = u32(pos + 28);
            }
        } else if (tag == "data") {
            const auto width = w.bits / 8;
            for (std::size_t i = pos + 8; i + width <= pos + 8 + length; i += width) {
                std::uint64_t v = 0;
                for (unsigned k = 0; k < width; ++k)
                    v |= std::uint64_t(b.at(i + k)) << (8 * k);
                if (width > 1 && (v >> (w.bits - 1)) & 1)
                    w.samples.push_back(static_cast<std::int64_t>(v) - (std::int64_t(1) << w.bits));
                else
                    w.samples.push_back(static_cast<std::int64_t>(v));
            }
        }
        pos += 8 + length + (length & 1u);
    }
    return w;
}
const std::vector<double>& shaper_coefficients(NoiseShaping s) {
    // Copied from the historical dither.h, independently of the implementation.
    static const std::vector<double> none, simple{1}, second{1.287, -0.651},
        third{1.329, -0.735, 0.0646},
        ninth{2.203, -3.210, 3.970, -4.404, 3.668, -2.656, 1.644, -0.767, 0.118},
        sbm{1.47933,   -1.59032,  1.64436,    -1.36613,   0.926704,    -0.557931,
            -0.267859, -0.106726, -0.0285161, 0.00123066, -0.00616555, 0.003067};
    switch (s) {
    case NoiseShaping::simple:
        return simple;
    case NoiseShaping::second_order:
        return second;
    case NoiseShaping::third_order:
        return third;
    case NoiseShaping::ninth_order:
        return ninth;
    case NoiseShaping::sony_sbm:
        return sbm;
    default:
        return none;
    }
}
// Error power in eight equal bands from 0 to half the sample rate, measured by
// an averaged periodogram, and the power predicted for white residual power
// sigma2 through the shaper's noise transfer 1 - sum c_k z^-k.
using Bands = std::array<double, 8>;
Bands measured_bands(const std::vector<double>& e) {
    constexpr std::size_t n = 1024;
    constexpr double pi = 3.141592653589793;
    // Hann window and half-overlapped segments limit leakage into deep notches.
    std::vector<double> window(n), cosine(n), sine(n);
    double power = 0;
    for (std::size_t i = 0; i < n; ++i) {
        window[i] = 0.5 - 0.5 * std::cos(2 * pi * double(i) / double(n));
        power += window[i] * window[i];
        cosine[i] = std::cos(2 * pi * double(i) / double(n));
        sine[i] = std::sin(2 * pi * double(i) / double(n));
    }
    Bands bands{};
    std::size_t segments = 0;
    for (std::size_t start = 0; start + n <= e.size(); start += n / 2, ++segments)
        for (std::size_t k = 1; k < n / 2; ++k) {
            double re = 0, im = 0;
            for (std::size_t i = 0; i < n; ++i) {
                const double x = window[i] * e[start + i];
                re += x * cosine[(k * i) % n];
                im -= x * sine[(k * i) % n];
            }
            bands[k * 8 / (n / 2)] += (re * re + im * im) / power;
        }
    for (auto& b : bands)
        b /= double(segments);
    return bands;
}
Bands predicted_bands(const std::vector<double>& c, double sigma2) {
    constexpr std::size_t n = 1024;
    Bands bands{};
    for (std::size_t k = 1; k < n / 2; ++k) {
        const double w = 2 * 3.141592653589793 * double(k) / double(n);
        double re = 1, im = 0;
        for (std::size_t j = 0; j < c.size(); ++j) {
            re -= c[j] * std::cos(w * double(j + 1));
            im += c[j] * std::sin(w * double(j + 1));
        }
        bands[k * 8 / (n / 2)] += sigma2 * (re * re + im * im);
    }
    return bands;
}
void quantizer_tests(const fs::path& dir) {
    // Rounding and clipping at every container size, independent of libsndfile.
    for (unsigned bits : {8u, 12u, 20u, 24u, 32u}) {
        const double s = std::ldexp(1.0, static_cast<int>(bits) - 1);
        const std::vector<float> x{0,
                                   2,
                                   -2,
                                   1,
                                   -1,
                                   static_cast<float>(1.5 / s),
                                   static_cast<float>(-1.5 / s),
                                   static_cast<float>(0.4 / s)};
        const auto y = quantize_bits(bits, {}, x);
        const auto high = static_cast<std::int64_t>(s) - 1, low = -static_cast<std::int64_t>(s);
        require(y[0] == 0 && y[1] == high && y[2] == low && y[3] == high && y[4] == low &&
                    y[5] == 2 && y[6] == -1 && y[7] == 0,
                "integer rounding and clipping");
    }
    // The PCM16 wrapper is exactly the 16-bit quantizer, dither sequence included.
    std::vector<float> ramp(5000);
    for (std::size_t i = 0; i < ramp.size(); ++i)
        ramp[i] = 0.4f * std::sin(0.01f * static_cast<float>(i));
    for (auto d : {Dither::none, Dither::triangular, Dither::triangular_highpass}) {
        const auto wide = quantize_bits(16, {d, 3}, ramp, 2);
        const auto narrow = quantize(d, 3, ramp, 2);
        require(std::equal(wide.begin(), wide.end(), narrow.begin()), "PCM16 wrapper");
    }
    // DIAG-5: the clip count per channel. +1 rounds to 2^(B-1), one step past
    // the largest value, so it clips; -1 and a sample that rounds to exactly
    // the largest value do not. Infinity counts, NaN does not; reset() clears.
    {
        Quantizer q(2, 16);
        const std::vector<float> x{1,
                                   -1,
                                   static_cast<float>(32767.0 / 32768),
                                   -2,
                                   2,
                                   std::numeric_limits<float>::infinity(),
                                   std::numeric_limits<float>::quiet_NaN(),
                                   0.5f};
        std::vector<std::int32_t> out(x.size());
        q.quantize(x, out);
        require(q.clipped(0) == 2 && q.clipped(1) == 2 && q.clipped(2) == 0,
                "clip counts per channel");
        q.quantize(std::span<const float>(x).first(2), std::span(out).first(2));
        require(q.clipped(0) == 3 && q.clipped(1) == 2, "clip counts accumulate across calls");
        q.reset();
        require(q.clipped(0) == 0 && q.clipped(1) == 0, "reset clears clip counts");
        // Dither is counted: at 32767/32768 plain rounding never clips, but
        // TPDF dither of up to one step takes some samples over and not others.
        Quantizer plain(1, 16), dithered(1, 16, {Dither::triangular, 9});
        const std::vector<float> edge(1000, static_cast<float>(32767.0 / 32768));
        std::vector<std::int32_t> edge_out(edge.size());
        plain.quantize(edge, edge_out);
        dithered.quantize(edge, edge_out);
        require(plain.clipped(0) == 0 && dithered.clipped(0) > 0 && dithered.clipped(0) < 1000,
                "dithered clips counted after the dither");
        // The writer reports its quantizer's counts, still after close(), and
        // none for float output, which it never clips.
        const auto clips = dir / "clip-count.wav";
        AudioWriter pcm(clips, {48000, 2}, wav_pcm16);
        pcm.write(std::vector<float>{1.5f, 0.25f, -1.5f, 0.25f, 0.5f, 1.0f});
        pcm.close();
        require(pcm.clipped_samples() == std::vector<std::uint64_t>{2, 1},
                "writer clip counts per channel");
        AudioWriter real(clips, {48000, 2}, wav_float);
        real.write(std::vector<float>{1.5f, 0.25f});
        real.close();
        require(real.clipped_samples().empty(), "float writer has no clip counts");
    }
    rejects([&] { Quantizer q(1, 7); });
    rejects([&] { Quantizer q(1, 33); });
    rejects([&] { Quantizer q(1, 16, {{}, 0, static_cast<NoiseShaping>(42)}); });

    // Noise shaping. With the historical coefficients c, y = round(S x - H + d)
    // where H = sum c_k e[n-k] and e = y - (S x - H). Recomputing e from the
    // output must give a plain rounding residual (|e| <= 1/2 undithered, < 3/2
    // with TPDF); other coefficients would leave their difference in e. Shaping
    // must also push error power out of the low band.
    std::vector<float> music(4096 * 6);
    for (std::size_t i = 0; i < music.size(); ++i)
        music[i] = 0.3f * std::sin(0.0021f * static_cast<float>(i)) +
                   0.01f * std::sin(0.37f * static_cast<float>(i));
    for (auto shaping :
         {NoiseShaping::none, NoiseShaping::simple, NoiseShaping::second_order,
          NoiseShaping::third_order, NoiseShaping::ninth_order, NoiseShaping::sony_sbm}) {
        for (auto d : {Dither::none, Dither::triangular}) {
            for (unsigned bits : {8u, 16u}) {
                const auto y = quantize_bits(bits, {d, 11, shaping}, music);
                const auto& c = shaper_coefficients(shaping);
                const double scale = std::ldexp(1.0, static_cast<int>(bits) - 1);
                // Recovering e from the output divides by the noise transfer
                // function. Sony SBM's has a zero outside the unit circle
                // (|z| = 1.084), so a last-bit difference between this
                // recomputation and the quantizer's own (for example a fused
                // multiply-add on arm64) grows 1.084 times per sample. Checking
                // its first 192 samples keeps that growth below 1e-7.
                const std::size_t checked = shaping == NoiseShaping::sony_sbm ? 192 : music.size();
                std::vector<double> e(music.size()), total(music.size());
                double worst = 0;
                for (std::size_t n = 0; n < music.size(); ++n) {
                    total[n] = static_cast<double>(y[n]) - static_cast<double>(music[n]) * scale;
                    double feedback = 0;
                    for (std::size_t k = 0; k < c.size() && k < n; ++k)
                        feedback += c[k] * e[n - 1 - k];
                    e[n] = static_cast<double>(y[n]) -
                           (static_cast<double>(music[n]) * scale - feedback);
                    if (n < checked)
                        worst = std::max(worst, std::abs(e[n]));
                }
                if (worst > (d == Dither::none ? 0.5 + 1e-6 : 1.5 + 1e-6))
                    throw std::runtime_error(
                        "noise-shaper residual is not a rounding error: shaper " +
                        std::to_string(static_cast<int>(shaping)) + ", " + std::to_string(bits) +
                        " bits, dither " + std::to_string(static_cast<int>(d)) + ", worst " +
                        std::to_string(worst));
                if (bits != 16 || d != Dither::triangular)
                    continue;
                // TPDF dither (1/6 LSB^2) plus rounding (1/12) leaves white e of
                // power 1/4; its shaped spectrum must follow the transfer function.
                const auto got = measured_bands(total);
                const auto want = predicted_bands(c, 0.25);
                for (std::size_t b = 0; b < got.size(); ++b)
                    require(got[b] > 0.85 * want[b] && got[b] < 1.18 * want[b],
                            "shaped error spectrum follows the noise transfer function");
            }
        }
        // Overload: the shaper stays bounded and recovers after clipping.
        std::vector<float> loud(2000, 1.5f);
        loud.insert(loud.end(), 2000, 0.25f);
        const auto y = quantize_bits(16, {Dither::triangular, 1, shaping}, loud);
        for (std::size_t i = 3000; i < y.size(); ++i)
            require(std::abs(y[i] - 8192) < 64, "noise shaper recovers after clipping");
        // NaN and infinity neither escape nor disturb later samples.
        Quantizer q(1, 16, {Dither::none, 0, shaping});
        std::vector<float> bad{std::numeric_limits<float>::quiet_NaN(),
                               std::numeric_limits<float>::infinity(),
                               -std::numeric_limits<float>::infinity(),
                               0,
                               0,
                               0};
        std::vector<std::int32_t> out(bad.size());
        q.quantize(bad, out);
        require(out[0] == 0 && out[1] == 32767 && out[2] == -32768 && out[3] == 0 && out[4] == 0 &&
                    out[5] == 0,
                "nonfinite samples with noise shaping");
    }
    // Shaped output is reproducible and independent of chunking and reset.
    {
        const QuantizationOptions o{Dither::triangular_highpass, 5, NoiseShaping::ninth_order};
        const auto whole = quantize_bits(16, o, music, 2);
        Quantizer q(2, 16, o);
        std::vector<std::int32_t> pieces(music.size());
        for (std::size_t offset = 0, step = 2; offset < music.size(); step = step * 5 % 994 + 2) {
            const auto n = std::min(step, music.size() - offset);
            q.quantize(std::span<const float>(music).subspan(offset, n),
                       std::span<std::int32_t>(pieces).subspan(offset, n));
            offset += n;
        }
        require(whole == pieces, "noise shaping is independent of chunk boundaries");
        q.reset();
        q.quantize(music, pieces);
        require(whole == pieces, "reset clears the shaper");
    }

    // GAIN-1: integer headroom. Within the B-bit range the quantizer gives
    // the same integers as one of B + 1 bits fed half the sample (the target
    // and its rounding errors are identical), so any difference is clipping.
    // Output never clips while |sample| <= 1 - H / 2^(B-1), with
    // H = (1 + S)(1/2 + D) + 1/2 steps: D the largest dither (0, 1/2, 1) and S
    // the sum of the shaper's coefficient magnitudes. The dB figures in
    // docs/use/command-line.md#gain-and-attenuation come from this H.
    {
        const auto clipped = [](unsigned bits, QuantizationOptions o, const std::vector<float>& x) {
            std::vector<float> half(x.size());
            for (std::size_t i = 0; i < x.size(); ++i)
                half[i] = x[i] / 2;
            return quantize_bits(bits, o, x) != quantize_bits(bits + 1, o, half);
        };
        for (unsigned bits : {8u, 16u, 24u}) {
            const double scale = std::ldexp(1.0, static_cast<int>(bits) - 1);
            for (auto d : {Dither::none, Dither::rectangular, Dither::triangular,
                           Dither::triangular_highpass}) {
                const double largest = d == Dither::none ? 0 : d == Dither::rectangular ? 0.5 : 1;
                // GAIN-3: the library's figure, which --gain-db no-clip uses.
                for (auto shaping : {NoiseShaping::none, NoiseShaping::simple,
                                     NoiseShaping::second_order, NoiseShaping::third_order,
                                     NoiseShaping::ninth_order, NoiseShaping::sony_sbm}) {
                    double sum = 0;
                    for (const double c : shaper_coefficients(shaping))
                        sum += std::abs(c);
                    const double steps = (1 + sum) * (0.5 + largest) + 0.5;
                    require(quantization_headroom({d, 7, shaping}) == steps,
                            "quantization_headroom gives H");
                    // Rounded towards zero, so the bound holds for the float.
                    const auto a = std::nextafter(static_cast<float>(1 - steps / scale), 0.f);
                    std::vector<std::vector<float>> signals(5, std::vector<float>(4000));
                    std::uint64_t state = 99;
                    for (std::size_t i = 0; i < 4000; ++i) {
                        signals[0][i] = a;
                        signals[1][i] = -a;
                        signals[2][i] = i % 2 ? a : -a;
                        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
                        signals[3][i] = state >> 63 ? a : -a;
                        signals[4][i] = a * static_cast<float>(std::sin(0.003 * double(i)));
                    }
                    const QuantizationOptions o{d, 7, shaping};
                    for (const auto& x : signals)
                        require(!clipped(bits, o, x), "no clipping within the stated headroom");
                    // Full scale clips the positive end for every option.
                    require(clipped(bits, o, std::vector<float>(64, 1.f)),
                            "full-scale positive input clips");
                }
            }
            // Undithered and unshaped, the exact endpoints: from 1 - 1/2^B up,
            // a sample rounds to 2^(B-1) and clips by one step; at the negative
            // end, -1 itself and down to -(1 + 1/2^B) (the float nearest it)
            // round to -2^(B-1) and do not clip.
            const auto top = static_cast<float>(1 - 0.5 / scale);
            const auto bottom = static_cast<float>(-1 - 0.5 / scale);
            require(clipped(bits, {}, {top}) && !clipped(bits, {}, {std::nextafter(top, 0.f)}) &&
                        !clipped(bits, {}, {bottom}) &&
                        clipped(bits, {}, {std::nextafter(bottom, -2.f)}),
                    "exact undithered endpoints");
        }
    }

    // Writers: every integer format stores exactly the quantizer's samples,
    // left-justified for reduced valid bits, with matching header fields.
    struct Case {
        OutputEncoding format;
        unsigned container, valid;
        std::uint32_t mask;
    };
    for (const auto& c :
         {Case{wav_pcm8, 8, 8, 0}, Case{wav_pcm16, 16, 16, 0}, Case{wav_pcm24, 24, 24, 0},
          Case{wav_pcm24, 24, 20, 0}, Case{wav_pcm24, 24, 16, 0x3}, Case{wav_pcm32, 32, 32, 0},
          Case{wav_pcm32, 32, 24, 0x3}, Case{wav_pcm32, 32, 20, 0}, Case{wav_pcm16, 16, 12, 0}}) {
        const auto p = dir / "bits.wav";
        const QuantizationOptions o{Dither::triangular, 21, NoiseShaping::third_order,
                                    c.valid == c.container ? 0 : c.valid};
        {
            AudioWriter w(p, {44100, 2}, c.format, o, {c.mask});
            w.write(std::span<const float>(ramp).first(1000));
            w.write(std::span<const float>(ramp).subspan(1000));
            w.close();
        }
        const auto expected = quantize_bits(c.valid, o, ramp, 2);
        const auto got = read_wave(p);
        const bool extensible = c.mask || c.valid != c.container;
        require(got.bits == c.container && got.valid_bits == c.valid && got.mask == c.mask &&
                    got.channels == 2 && (got.tag == 0xfffe) == extensible,
                "integer WAV header fields");
        require(got.samples.size() == expected.size(), "integer WAV sample count");
        for (std::size_t i = 0; i < expected.size(); ++i) {
            const auto stored = c.container == 8 ? got.samples[i] - 128 : got.samples[i];
            require(stored ==
                        std::int64_t(expected[i]) * (std::int64_t(1) << (c.container - c.valid)),
                    "integer WAV samples");
        }
        // libsndfile reads reduced-valid-bit files at their full scale.
        AudioReader r(p);
        std::vector<float> back(ramp.size());
        require(r.read(back) == ramp.size() / 2, "integer WAV readback");
        for (std::size_t i = 0; i < ramp.size(); ++i)
            require(std::abs(back[i] - ramp[i]) < std::ldexp(40.0, -static_cast<int>(c.valid)),
                    "integer WAV readback level");
    }
    rejects([&] { AudioWriter w(dir / "x.wav", {48000, 1}, wav_pcm24, {{}, 0, {}, 7}); });
    rejects([&] { AudioWriter w(dir / "x.wav", {48000, 1}, wav_pcm24, {{}, 0, {}, 25}); });
    rejects([&] { AudioWriter w(dir / "x.wav", {48000, 1}, wav_pcm8, {{}, 0, {}, 16}); });
    require(container_bits(wav_pcm8.sample) == 8 && container_bits(wav_float.sample) == 0 &&
                container_bits(raw_float.sample) == 0,
            "container bits");
}
// Every container and sample type round-trips through libsndfile with the
// declared format; impossible combinations fail before a file is created.
void missing_flac(const fs::path& p, OutputEncoding e) {
    try {
        AudioWriter w(p, {44100, 2}, e);
    } catch (const std::runtime_error& error) {
        require(std::string(error.what()).find("without FLAC support") != std::string::npos,
                "a missing FLAC library is named");
        require(!fs::exists(p), "unavailable FLAC output creates no file");
        return;
    }
    throw std::runtime_error("FLAC output without FLAC support was accepted");
}
void container_tests(const fs::path& dir) {
    const std::vector<float> samples{-1, .5f, .25f, -.125f, 0, .75f, -.5f, .0625f};
    constexpr std::pair<Container, int> containers[]{
        {Container::wav, SF_FORMAT_WAV}, {Container::rf64, SF_FORMAT_RF64},
        {Container::w64, SF_FORMAT_W64}, {Container::aiff, SF_FORMAT_AIFF},
        {Container::caf, SF_FORMAT_CAF}, {Container::flac, SF_FORMAT_FLAC},
        {Container::raw, SF_FORMAT_RAW}};
    constexpr SampleType types[]{SampleType::pcm8,  SampleType::pcm16,   SampleType::pcm24,
                                 SampleType::pcm32, SampleType::float32, SampleType::float64};
    int written = 0;
    for (const auto& [container, sf_container] : containers)
        for (const auto type : types) {
            const OutputEncoding e{container, type};
            const auto p = dir / "container.audio";
            fs::remove(p);
            const bool flac_ok =
                type == SampleType::pcm8 || type == SampleType::pcm16 || type == SampleType::pcm24;
            const bool expected = container == Container::flac  ? flac_ok
                                  : container == Container::raw ? type != SampleType::pcm8
                                                                : true;
            require(supported(e) == expected, "supported() container/type table");
            if (!expected) {
                rejects([&] { AudioWriter w(p, {44100, 2}, e); });
                require(!fs::exists(p), "an unsupported encoding creates no file");
                continue;
            }
            if (!available(container)) {
                // A libsndfile without FLAC (the preview packages build it
                // that way) gets a clear refusal and no file.
                require(container == Container::flac, "only FLAC can be unavailable");
                missing_flac(p, e);
                continue;
            }
            {
                AudioWriter w(p, {44100, 2}, e);
                w.write(samples);
                w.close();
            }
            ++written;
            const auto bits = container_bits(type);
            if (container == Container::raw) {
                const auto width = bits ? bits / 8 : type == SampleType::float64 ? 8 : 4;
                require(fs::file_size(p) == samples.size() * width, "raw output size");
                const RawEncoding raw{type, false};
                AudioReader r(p, RawSpec{44100, 2}, raw);
                std::vector<float> got(samples.size());
                require(r.read(got) == 4 && got == samples, "raw output round-trips exactly");
                continue;
            }
            SF_INFO info{};
            SNDFILE* f = sf_open(p.string().c_str(), SFM_READ, &info);
            require(f != nullptr, "libsndfile opens every written container");
            const bool wav_family = container == Container::wav || container == Container::rf64 ||
                                    container == Container::w64;
            const int subtype = type == SampleType::pcm8
                                    ? (wav_family ? SF_FORMAT_PCM_U8 : SF_FORMAT_PCM_S8)
                                : type == SampleType::pcm16   ? SF_FORMAT_PCM_16
                                : type == SampleType::pcm24   ? SF_FORMAT_PCM_24
                                : type == SampleType::pcm32   ? SF_FORMAT_PCM_32
                                : type == SampleType::float32 ? SF_FORMAT_FLOAT
                                                              : SF_FORMAT_DOUBLE;
            require((info.format & SF_FORMAT_TYPEMASK) == sf_container &&
                        (info.format & SF_FORMAT_SUBMASK) == subtype && info.channels == 2 &&
                        info.samplerate == 44100 && info.frames == 4,
                    "written container, sample type and metadata");
            std::vector<double> got(samples.size());
            require(sf_readf_double(f, got.data(), 4) == 4, "read written container");
            sf_close(f);
            // These samples are exact in every type (pcm8 has 1/128 steps).
            for (std::size_t i = 0; i < samples.size(); ++i)
                require(got[i] == samples[i], "container samples are exact");
        }
    require(written == (available(Container::flac) ? 38 : 35),
            "every supported encoding was written");
    if (!available(Container::flac))
        std::cout << "libsndfile has no FLAC: checked that FLAC output is refused\n";
    // Header features that only the wav container carries.
    rejects([&] {
        AudioWriter w(dir / "x.flac", {48000, 2}, {Container::flac, SampleType::pcm24}, {}, {0x3});
    });
    rejects([&] {
        QuantizationOptions q;
        q.valid_bits = 20;
        AudioWriter w(dir / "x.aiff", {48000, 1}, {Container::aiff, SampleType::pcm24}, q);
    });
    require(!fs::exists(dir / "x.flac") && !fs::exists(dir / "x.aiff"),
            "rejected header features create no file");
    // Integer output is quantized like WAV: dither applies, and stays reproducible.
    const auto flac = dir / "dither.flac";
    QuantizationOptions q{Dither::triangular, 3};
    for (int pass = available(Container::flac) ? 0 : 2; pass < 2; ++pass) {
        AudioWriter w(pass ? dir / "dither.wav" : flac, {48000, 1},
                      pass ? OutputEncoding{Container::wav, SampleType::pcm16}
                           : OutputEncoding{Container::flac, SampleType::pcm16},
                      q);
        w.write(std::vector<float>(64, 1e-5f));
        w.close();
    }
    if (available(Container::flac)) {
        AudioReader a(flac), b(dir / "dither.wav");
        std::vector<float> x(64), y(64);
        require(a.read(x) == 64 && b.read(y) == 64 && x == y,
                "FLAC and WAV PCM16 carry the same quantized samples");
    }
    for (const auto& name : {"container.audio", "dither.flac", "dither.wav"})
        fs::remove(dir / name);
}
// RAW input in every sample type and byte order decodes the same values.
void raw_encoding_tests(const fs::path& dir) {
    const auto p = dir / "encoded.raw";
    struct Case {
        RawEncoding encoding;
        std::vector<unsigned char> bytes; // 0.5, -1, then the most negative step
        float last;
    };
    const std::vector<Case> cases{
        {{SampleType::pcm16, false}, {0x00, 0x40, 0x00, 0x80, 0x01, 0x00}, 1.f / 32768},
        {{SampleType::pcm16, true}, {0x40, 0x00, 0x80, 0x00, 0x00, 0x01}, 1.f / 32768},
        {{SampleType::pcm24, false},
         {0x00, 0x00, 0x40, 0x00, 0x00, 0x80, 0xff, 0xff, 0xff},
         -1.f / 8388608},
        {{SampleType::pcm24, true},
         {0x40, 0x00, 0x00, 0x80, 0x00, 0x00, 0xff, 0xff, 0xff},
         -1.f / 8388608},
        {{SampleType::pcm32, false}, {0, 0, 0, 0x40, 0, 0, 0, 0x80, 0, 0, 0, 0x20}, .25f},
        {{SampleType::pcm32, true}, {0x40, 0, 0, 0, 0x80, 0, 0, 0, 0x20, 0, 0, 0}, .25f},
        {{SampleType::float32, true}, {0x3f, 0, 0, 0, 0xbf, 0x80, 0, 0, 0x3e, 0x80, 0, 0}, .25f},
        {{SampleType::float64, false},
         {0, 0, 0, 0, 0, 0, 0xe0, 0x3f, 0, 0, 0, 0, 0, 0, 0xf0, 0xbf, 0, 0, 0, 0, 0, 0, 0xd0, 0x3f},
         .25f},
        {{SampleType::float64, true},
         {0x3f, 0xe0, 0, 0, 0, 0, 0, 0, 0xbf, 0xf0, 0, 0, 0, 0, 0, 0, 0x3f, 0xd0, 0, 0, 0, 0, 0, 0},
         .25f},
    };
    for (const auto& c : cases) {
        {
            std::ofstream f(p, std::ios::binary | std::ios::trunc);
            f.write(reinterpret_cast<const char*>(c.bytes.data()),
                    static_cast<std::streamsize>(c.bytes.size()));
        }
        {
            AudioReader r(p, RawSpec{48000, 1}, c.encoding);
            std::vector<float> got(8);
            require(r.declared_frames() == 3u, "RAW frame count uses the sample width");
            require(r.read(got) == 3 && got[0] == .5f && got[1] == -1.f && got[2] == c.last,
                    "RAW sample type decodes");
        }
        {
            // One frame at a time reads every frame, whatever the sample width.
            AudioReader r(p, RawSpec{48000, 1}, c.encoding);
            std::vector<float> one(1), all;
            while (r.read(one) == 1)
                all.push_back(one[0]);
            require(all == std::vector<float>{.5f, -1.f, c.last}, "RAW reads frame by frame");
        }
        // A file that is not a whole number of samples is rejected.
        {
            std::ofstream f(p, std::ios::binary | std::ios::app);
            f.put(0);
        }
        rejects([&] { AudioReader bad(p, RawSpec{48000, 1}, c.encoding); });
    }
    try {
        AudioReader r(p, RawSpec{48000, 1}, {SampleType::pcm8, false});
        throw std::runtime_error("RAW pcm8 accepted");
    } catch (const std::invalid_argument&) {
        // The encoding itself was refused, before checking the file size.
    }
    // The encoding is ignored when the file has a header.
    wave(dir / "header.wav", 48000, 1, {.5f});
    {
        AudioReader h(dir / "header.wav", std::nullopt, {SampleType::pcm16, true});
        std::vector<float> one(1);
        require(h.read(one) == 1 && one[0] == .5f, "a header overrides the RAW encoding");
    } // Closed before removal: Windows cannot delete an open file.
    fs::remove(p);
    fs::remove(dir / "header.wav");
}
// libsndfile, not a list of signatures, decides what counts as a sound-file
// header, so a .pcm or .raw filter that has one is still read through it.
void sound_file_header_tests(const fs::path& dir) {
    const auto bytes = [&](const char* name, const std::vector<unsigned char>& b) {
        std::ofstream f(dir / name, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
        return dir / name;
    };
    for (const auto container :
         {Container::wav, Container::rf64, Container::w64, Container::aiff, Container::caf}) {
        const auto p = dir / "headered.raw";
        {
            AudioWriter w(p, {48000, 1}, OutputEncoding{container, SampleType::pcm16});
            w.write(std::vector<float>{.5f, .25f});
            w.close();
        }
        require(sound_file_header(p), "every container Convolver writes has a header");
        fs::remove(p);
    }
    // Sun/NeXT AU: big-endian header (magic, offset, size, float32, rate, mono).
    const auto au =
        bytes("sun.pcm", {'.', 's', 'n', 'd', 0,    0,    0, 24, 0, 0, 0,    4,    0, 0,
                          0,   6,   0,   0,   0xac, 0x44, 0, 0,  0, 1, 0x3f, 0x80, 0, 0});
    require(sound_file_header(au), "an AU file has a header libsndfile recognises");
    // A recognised header that libsndfile cannot read still counts: it is
    // reported as a damaged sound file, not read as samples.
    require(
        sound_file_header(bytes("zero-channels.raw", {'.', 's', 'n', 'd', 0, 0, 0, 0, 0, 0, 0, 0})),
        "a damaged AU header still counts as a header");
    require(!sound_file_header(bytes("drc.raw", {0, 0, 0, 0x3f, 0, 0, 0x80, 0x3e})),
            "float samples have no header");
    require(!sound_file_header(bytes("short.raw", {0, 0, 0x80})), "a 3-byte file has no header");
    require(!sound_file_header(bytes("silence.raw", std::vector<unsigned char>(64))),
            "zero samples have no header");
    // Realistic raw filters (4096 small f32le samples) whose first sample
    // happens to start like a weak libsndfile signature. libsndfile itself
    // would claim both: the MPEG one fails to open, the MPC 2000 one opens.
    const auto filter = [&](const char* name, std::array<unsigned char, 4> first) {
        std::vector<unsigned char> b(first.begin(), first.end());
        std::uint32_t state = 12345;
        for (int i = 1; i < 4096; ++i) {
            state = state * 1664525u + 1013904223u;
            const float v = static_cast<float>(static_cast<std::int32_t>(state)) * 1e-12f;
            const auto word = std::bit_cast<std::uint32_t>(v);
            for (int k = 0; k < 4; ++k)
                b.push_back(static_cast<unsigned char>(word >> (8 * k)));
        }
        return bytes(name, b);
    };
    // f32le 1159.875 is FF FB 90 44, a bare MPEG frame sync.
    require(!sound_file_header(filter("sync.raw", {0xff, 0xfb, 0x90, 0x44})),
            "a bare MPEG frame sync is not a header");
    // f32le 1.0001222 is 01 04 80 3F, libsndfile's two-byte MPC 2000 marker.
    require(!sound_file_header(filter("mpc.raw", {0x01, 0x04, 0x80, 0x3f})),
            "an MPC 2000 marker is not a header");
    // Markers libsndfile does not report: BW64, and an AU encoding it lacks.
    require(sound_file_header(
                bytes("bw.raw", {'B', 'W', '6', '4', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 0, 0, 0, 0})),
            "a BW64 marker is a header");
    require(sound_file_header(
                bytes("unknown.raw", {'.', 's', 'n', 'd', 0,    0,    0, 24, 0, 0, 0, 4, 0, 0,
                                      0,   99,  0,   0,   0xac, 0x44, 0, 0,  0, 1, 0, 0, 0, 0})),
            "an AU in an encoding libsndfile lacks is a header");
    require(!sound_file_header(dir / "absent.raw") && !sound_file_header(dir) &&
                !sound_file_header("-"),
            "only existing regular files are examined");
#ifndef _WIN32
    // A named pipe is never opened: opening it would block until a writer came.
    const auto pipe = dir / "pipe.raw";
    require(mkfifo(pipe.c_str(), 0600) == 0, "mkfifo");
    require(!sound_file_header(pipe), "a named pipe is not examined");
    fs::remove(pipe);
#endif
    for (const auto* name : {"sun.pcm", "zero-channels.raw", "drc.raw", "short.raw", "silence.raw",
                             "sync.raw", "mpc.raw", "bw.raw", "unknown.raw"})
        fs::remove(dir / name);
}
// DIAG-29: the readers' own refusals, shared by the macOS reader (which
// only macOS builds compile), say what happened with a Cause and Fix.
void reader_advice_tests(const fs::path& dir) {
    const auto advised = [](const Advice& a, const std::string& problem, const std::string& cause) {
        return a.problem == problem && a.cause.find(cause) != std::string::npos &&
               detail::ends_sentence(a.cause) && !a.fix.empty() && detail::ends_sentence(a.fix);
    };
    const auto named = "cannot open sound file " + detail::utf8_string(dir / "absent.wav");
    require(advised(detail::open_refusal(dir / "absent.wav", detail::OpenRefusal::missing), named,
                    "There is no file at that path."),
            "a missing sound file");
    require(advised(detail::open_refusal(dir, detail::OpenRefusal::missing),
                    "cannot open sound file " + detail::utf8_string(dir), "not a file"),
            "a folder chosen as a sound file");
    require(advised(detail::open_refusal("-", detail::OpenRefusal::missing),
                    "cannot open sound file -", "standard input"),
            "standard input as a sound file");
    const auto access = detail::open_refusal(dir / "absent.wav", detail::OpenRefusal::access,
                                             "Core Audio error -54", "A sandboxed host.");
    require(advised(access, named, "did not let this program read it (Core Audio error -54).") &&
                access.fix == detail::permissions_fix && access.note == "A sandboxed host.",
            "a sound file the system refused, with the code and the sandbox note");
    for (const auto why :
         {detail::OpenRefusal::damaged, detail::OpenRefusal::encoding, detail::OpenRefusal::other})
        require(advised(detail::open_refusal(dir / "absent.wav", why, "code"), named, " (code)."),
                "the system's code ends the cause");
    require(advised(detail::read_failure(dir / "absent.wav", "code"),
                    "cannot read sound file " + detail::utf8_string(dir / "absent.wav") +
                        ": reading stopped part way",
                    "(code)."),
            "a read that failed part way");
    require(advised(detail::read_failure(dir / "absent.wav", "code.", true),
                    "cannot finish reading sound file " + detail::utf8_string(dir / "absent.wav"),
                    "closed (code)."),
            "a close that failed, without the system's own full stop");
    const auto piped = detail::read_failure("-", "code");
    require(advised(piped, "cannot read standard input: reading stopped part way", "(code).") &&
                piped.fix.find("sends the audio to standard input") != std::string::npos,
            "standard input that failed part way");
    const auto fraction = detail::unsupported_rate(dir / "absent.wav", 44100.5);
    require(
        fraction.problem.ends_with("its sample rate, 44100.5 Hz, is not a whole number of hertz"),
        "a fractional rate: " + fraction.problem);
    // A header's rate out of range, through the libsndfile reader.
    const auto fast = dir / "fast.wav";
    wave(fast, 48000, 1, {.5f, .25f});
    {
        std::fstream f(fast, std::ios::binary | std::ios::in | std::ios::out);
        const std::uint32_t rate = 800000;
        f.seekp(24);
        for (int b = 0; b < 4; ++b)
            f.put(static_cast<char>((rate >> (8 * b)) & 0xffU));
    }
    try {
        detail::libsndfile_files().open(fast);
        throw std::runtime_error("an 800 kHz header was read");
    } catch (const std::runtime_error& e) {
        require(advised(detail::advice_of(e),
                        "unsupported sound file " + detail::utf8_string(fast) +
                            ": its sample rate, 800000 Hz, is outside 1 to 768000 Hz",
                        "usually means the file is damaged"),
                std::string("an 800 kHz header: ") + e.what());
    }
    fs::remove(fast);
}
// PERF-6: paths of one configuration that name the same file share one decode.
// Each path still gets its own channel, errors keep their locations, and the
// decoded-sample limit charges every reference as before (limits_tests).
// IO-12 (jrp's review of ca12f773): a Wave64 file with
// WAVE_FORMAT_EXTENSIBLE and float samples, as FFmpeg writes one, gives its
// own samples as a filter and as input; libsndfile alone read 1.0 as
// 0.49609375. Encodings it would still misread are refused with advice.
void wave64_tests(const fs::path& dir) {
    const auto message = [](auto load) -> std::string {
        try {
            load();
        } catch (const std::runtime_error& e) {
            return e.what();
        }
        return {};
    };
    for (const auto& c : convolver::test::wave64_files(dir)) {
        const auto path = dir / c.name;
        const std::string name = c.name;
        if (c.expected.empty()) {
            const auto filter = message([&] { load_configuration(path); });
            const auto input = message([&] { AudioReader reader(path); });
            require(filter.find(name) != std::string::npos && input.find(name) != std::string::npos,
                    name + " is not refused, naming the file, as a filter and as input");
            const bool cut = name == "float32-cut.w64" || name == "short-format.w64";
            require(input.find(cut ? "Export it again" : "Convert it to WAV") != std::string::npos,
                    name + " is refused without the advice for its fault: " + input);
            continue;
        }
        const auto read = load_configuration(path, {48000, c.channels, 0});
        require(read.paths.size() == c.channels, name + " does not read as its channels");
        for (std::size_t ch = 0; ch < c.channels; ++ch)
            require(read.paths[ch].impulse == c.expected[ch],
                    name + ": channel " + std::to_string(ch + 1) +
                        " does not hold its own samples as a filter");
        AudioReader reader(path);
        require(reader.info().sample_rate == 48000 && reader.info().channels == c.channels &&
                    reader.declared_frames() == c.expected[0].size(),
                name + " as input: the wrong rate, channels or length");
        std::vector<float> got(c.channels * (c.expected[0].size() + 3));
        const auto frames = reader.read(got);
        for (std::size_t f = 0; f < frames; ++f)
            for (std::size_t ch = 0; ch < c.channels; ++ch)
                require(got[f * c.channels + ch] == c.expected[ch][f],
                        name + " as input: frame " + std::to_string(f) + " is not its own");
        require(frames == c.expected[0].size() && reader.read(got) == 0,
                name + " as input: the wrong number of frames");
        reader.close();
        rejects([&] { reader.read(got); });
    }
    // ROBUST-21: a file cut short after it was opened, on a whole frame (as
    // while a program writes or replaces it), is refused, not read as
    // shorter. 64-bit samples, so the audio chunk needs no padding. A
    // megabyte of them: macOS's C library reads the block it seeks to when
    // the file is opened, so the cut must lie well past it. POSIX only:
    // Windows may not shorten a file that is open.
#ifndef _WIN32
    {
        const auto cut = dir / "float64-cut-later.w64";
        convolver::test::extensible_wave64(
            cut, 1, 3, 64, convolver::test::wave64_samples(std::vector<double>(1 << 17, .5), 64));
        AudioReader reader(cut);
        fs::resize_file(cut, fs::file_size(cut) - 16);
        std::vector<float> got(4096);
        const auto why = message([&] {
            while (reader.read(got) != 0) {
            }
        });
        require(why.find("its audio ends before the length its header records") !=
                    std::string::npos,
                "a Wave64 file cut short after opening is read as shorter: " + why);
    }
    // Through a pipe the header cannot be looked at first: a Wave64 file
    // that libsndfile reports as integer PCM is refused, as an extensible
    // header's float, A-law or µ-law samples are reported so. One it reports
    // as float (plain float Wave64, as Convolver writes it), A-law or µ-law
    // (with an ordinary header) is what it says, and is still read.
    {
        AudioWriter writer(dir / "plain-float.w64", {48000, 1},
                           {Container::w64, SampleType::float32});
        writer.write(std::vector<float>{1, .5f});
        writer.close();
    }
    // Eight samples: libsndfile counts a Wave64 data chunk's padding as audio.
    convolver::test::plain_wave64(dir / "plain-alaw.w64", 6, 8, "\xaa\x2a\xaa\x2a\xaa\x2a\xaa\x2a");
    convolver::test::plain_wave64(dir / "plain-ulaw.w64", 7, 8, "\x80\x00\x80\x00\x80\x00\x80\x00");
    const auto through_pipe = [&](const char* name) -> std::string {
        const auto pipe = dir / "wave64.pipe";
        fs::remove(pipe);
        require(mkfifo(pipe.c_str(), 0600) == 0, "mkfifo");
        std::ifstream source(dir / name, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(source)), {});
        const auto previous = std::signal(SIGPIPE, SIG_IGN);
        auto pending = std::async(std::launch::async, [&]() -> std::string {
            try {
                AudioReader reader(pipe);
                std::vector<float> got(8);
                const auto frames = reader.read(got);
                return "read " + std::to_string(frames) + " frames, first " +
                       std::to_string(got[0]);
            } catch (const std::runtime_error& e) {
                return e.what();
            }
        });
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        int writer = -1;
        while (writer < 0 && std::chrono::steady_clock::now() < deadline) {
            writer = open(pipe.c_str(), O_WRONLY | O_NONBLOCK);
            if (writer < 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        require(writer >= 0, std::string(name) + " through a pipe: the reader never opened it");
        (void)!write(writer, bytes.data(), bytes.size()); // Small enough for one write.
        close(writer);
        const auto result = pending.get();
        std::signal(SIGPIPE, previous);
        fs::remove(pipe);
        return result;
    };
    const auto piped_float = through_pipe("float32.w64");
    require(piped_float.find("not read from a pipe") != std::string::npos &&
                piped_float.find("Save it to a file") != std::string::npos,
            "an extensible float Wave64 file through a pipe is not refused: " + piped_float);
    const auto piped_alaw = through_pipe("alaw.w64");
    require(piped_alaw.find("not read from a pipe") != std::string::npos,
            "an extensible A-law Wave64 file through a pipe is not refused: " + piped_alaw);
    const auto piped_plain = through_pipe("plain-float.w64");
    require(piped_plain == "read 2 frames, first 1.000000",
            "a plain float Wave64 file through a pipe is not read: " + piped_plain);
    for (const char* name : {"plain-alaw.w64", "plain-ulaw.w64"}) {
        // The same samples through the pipe as from the file.
        AudioReader file(dir / name);
        std::vector<float> got(8);
        const auto frames = file.read(got);
        require(frames == 8 && got[0] > .9f && got[1] < -.9f,
                std::string(name) + " as a file: not its own samples");
        const auto piped = through_pipe(name);
        require(piped == "read 8 frames, first " + std::to_string(got[0]),
                std::string("an ordinary A-law or µ-law Wave64 file through a pipe is not read: ") +
                    name + ": " + piped);
    }
#endif
    // A nonfinite sample is the file's fault, not a sample type a .cfg gave.
    convolver::test::extensible_wave64(dir / "nan.w64", 1, 3, 32,
                                       convolver::test::wave64_samples({.5, std::nan("")}, 32));
    const auto nan = message([&] { load_configuration(dir / "nan.w64"); });
    require(nan.find("invalid sample") != std::string::npos &&
                nan.find("frame 1") != std::string::npos &&
                nan.find("Headerless") == std::string::npos,
            "a NaN in an extensible float Wave64 file is not reported as the file's: " + nan);
    // PERF-42: an empty one decodes nothing from a buffer never allocated.
    convolver::test::extensible_wave64(dir / "empty.w64", 1, 3, 32, "");
    (void)message([&] { load_configuration(dir / "empty.w64"); });
}
// Scalar reference for the five supported RAW sample types.
float decode_raw(const std::byte* p, RawEncoding e, std::size_t width) {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < width; ++i) {
        const auto byte = std::to_integer<std::uint64_t>(p[e.big_endian ? width - 1 - i : i]);
        v |= byte << (8 * i);
    }
    if (e.sample == SampleType::float32)
        return std::bit_cast<float>(static_cast<std::uint32_t>(v));
    if (e.sample == SampleType::float64)
        return static_cast<float>(std::bit_cast<double>(v));
    // A signed PCM value wraps at the sign bit. Scale its range to [-1, 1).
    const auto bits = static_cast<int>(8 * width);
    const auto sign = std::int64_t{1} << (bits - 1);
    auto value = static_cast<std::int64_t>(v);
    if (value >= sign)
        value -= 2 * sign;
    return static_cast<float>(std::ldexp(static_cast<double>(value), 1 - bits));
}
// PERF-42: compare bit for bit, allowing any NaN for a NaN. A 32-bit x86
// return may quiet a signalling one, and the readers refuse both.
void raw_block_tests() {
    using detail::decode_raw_samples;
    // Nothing to decode, from a buffer never allocated (an empty file's).
    decode_raw_samples(nullptr, 0, {SampleType::float32, std::endian::native == std::endian::big},
                       nullptr);
    std::uint64_t state = 42;
    std::vector<std::byte> bytes(8 * 1000);
    for (auto& b : bytes)
        b = std::byte(detail::splitmix64(state) & 255);
    // Integers' extremes, and float zeros, infinities and NaNs, among the noise.
    for (std::size_t i = 0; i < 8; ++i) {
        bytes[i] = std::byte{0};
        bytes[8 + i] = std::byte{0xFF};
        bytes[16 + i] = std::byte(i ? 0 : 0x80);
    }
    for (const auto sample : {SampleType::pcm16, SampleType::pcm24, SampleType::pcm32,
                              SampleType::float32, SampleType::float64}) {
        const auto width = detail::raw_sample_bytes(sample);
        const auto count = bytes.size() / width;
        for (const bool big : {false, true}) {
            const RawEncoding encoding{sample, big};
            std::vector<float> block(count, 7.f);
            decode_raw_samples(bytes.data(), count, encoding, block.data());
            for (std::size_t i = 0; i < count; ++i) {
                const auto one = decode_raw(bytes.data() + i * width, encoding, width);
                require(std::isnan(one) ? std::isnan(block[i])
                                        : std::bit_cast<std::uint32_t>(one) ==
                                              std::bit_cast<std::uint32_t>(block[i]),
                        "raw sample " + std::to_string(i) + " of width " + std::to_string(width) +
                            (big ? " big-endian" : "") + " decodes differently in a block");
            }
        }
    }
}

void shared_filter_files(const fs::path& dir) {
    auto message = [](const fs::path& p) -> std::string {
        try {
            load_configuration(p);
        } catch (const std::exception& e) {
            return e.what();
        }
        throw std::runtime_error("expected configuration rejection");
    };
    // Frame f of channel c holds 10 c + f.
    std::vector<float> three;
    for (std::size_t f = 0; f < 5; ++f)
        for (std::size_t c = 0; c < 3; ++c)
            three.push_back(float(10 * c + f));
    wave(dir / "three.wav", 48000, 3, three);
    wave(dir / "other.wav", 48000, 1, {.5f, .25f});
    // Channel 2 twice (copied, then moved), channel 0 once and channel 1 never.
    text_file(dir / "shared.cfg", "48000 1 4 0\n0\n0 0 0 0\n"
                                  "three.wav\n2\n0\n0\n"
                                  "other.wav\n0\n0\n1\n"
                                  "three.wav\n0\n0\n2\n"
                                  "three.wav\n2\n0\n3\n");
    const auto shared = load_configuration(dir / "shared.cfg");
    const std::vector<std::vector<float>> expected{
        {20, 21, 22, 23, 24}, {.5f, .25f}, {0, 1, 2, 3, 4}, {20, 21, 22, 23, 24}};
    require(shared.paths.size() == 4, "shared file: path count");
    for (std::size_t i = 0; i < 4; ++i)
        require(shared.paths[i].impulse == expected[i], "shared file: each path's channel");
    // A later path naming a channel the file lacks fails at its own line.
    text_file(dir / "shared-range.cfg", "48000 1 2 0\n0\n0 0\n"
                                        "three.wav\n1\n0\n0\n"
                                        "three.wav\n3\n0\n1\n");
    const auto range = message(dir / "shared-range.cfg");
    require(range.find("shared-range.cfg:9:1: IR channel 3 out of range\nCause: The IR file "
                       "has 3 channels") != std::string::npos,
            "shared file: a later out-of-range channel is located at its path");
#ifndef _WIN32
    // A named pipe can be read only once, so it shows whether the loader opens
    // a file again for each path. Two paths name one pipe, read as a raw filter.
    const auto pipe = dir / "shared.raw";
    require(mkfifo(pipe.c_str(), 0600) == 0, "mkfifo");
    text_file(dir / "shared-pipe.cfg",
              "48000 2 2 0\n0 0\n0 0\nshared.raw\n0\n0\n0\nshared.raw\n0\n1\n1\n");
    auto pending =
        std::async(std::launch::async, [&] { return load_configuration(dir / "shared-pipe.cfg"); });
    // Write once, as soon as the loader opens the pipe.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    int writer = -1;
    while (writer < 0 && std::chrono::steady_clock::now() < deadline) {
        writer = open(pipe.c_str(), O_WRONLY | O_NONBLOCK);
        if (writer < 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    require(writer >= 0, "shared pipe: the loader never opened it");
    const std::array<float, 3> taps{.5f, -.25f, .125f};
    require(write(writer, taps.data(), sizeof taps) == static_cast<ssize_t>(sizeof taps),
            "shared pipe: write");
    close(writer);
    if (pending.wait_for(std::chrono::seconds(20)) != std::future_status::ready) {
        // The loader opened the pipe again: release it, as often as it reopens,
        // so the test fails instead of hanging.
        while (pending.wait_for(std::chrono::milliseconds(100)) != std::future_status::ready) {
            const int again = open(pipe.c_str(), O_WRONLY | O_NONBLOCK);
            if (again >= 0)
                close(again);
        }
        require(false, "shared pipe: the loader opened the file once per path");
    }
    const auto piped = pending.get();
    const std::vector<float> want(taps.begin(), taps.end());
    require(piped.paths.size() == 2 && piped.paths[0].impulse == want &&
                piped.paths[1].impulse == want,
            "shared pipe: both paths get the samples");
    fs::remove(pipe);
#endif
    for (const auto* name :
         {"three.wav", "other.wav", "shared.cfg", "shared-range.cfg", "shared-pipe.cfg"})
        fs::remove(dir / name);
}
// CFG-5 (jrp, 12 December 2026): a configuration or list reached through a
// link names its files beside the file itself, at every level of a list,
// never beside the link, even where the link's folder has a file of the
// same name; absolute names are unchanged.
void linked_configurations(const fs::path& base) {
#ifdef _WIN32
    (void)base; // Links need a privilege on Windows; the rule is the same code.
#else
    const auto dir = base / "linked";
    const auto real = dir / "real", beside = dir / "beside", lists = dir / "lists",
               list_link = dir / "list-link";
    for (const auto& folder : {real, beside, lists, list_link})
        fs::create_directories(folder);
    const auto cfg = [](const std::string& ir) {
        return "48000 1 1 0\n0\n0\n" + ir + "\n0\n0\n0\n";
    };
    wave(real / "room.wav", 48000, 1, {.5f, 0});
    wave(beside / "room.wav", 48000, 1, {.25f, 0});
    wave(beside / "only-beside.wav", 48000, 1, {.125f, 0});
    text_file(real / "room.cfg", cfg("room.wav"));
    fs::create_symlink(real / "room.cfg", beside / "room.cfg");
    const auto first = [](const Configuration& c) { return c.paths.at(0).impulse.at(0); };

    // The IR beside the file the link leads to, not the one beside the link.
    std::vector<fs::path> sources;
    const auto linked = load_configuration(beside / "room.cfg", {}, &sources);
    require(first(linked) == .5f, "a linked .cfg reads the IR beside the real file");
    const auto watched = [&](const fs::path& p) {
        return std::find(sources.begin(), sources.end(), p) != sources.end();
    };
    require(watched(fs::canonical(real / "room.cfg")) &&
                watched(fs::canonical(real / "room.wav")) &&
                watched(fs::absolute(beside / "room.cfg").lexically_normal()) &&
                !watched(fs::canonical(beside / "room.wav")),
            "the sources hold the real files and the link, not the IR beside the link");

    // Repeated names share a decode, but each path keeps its own samples.
    text_file(real / "many.cfg", cfg("room.wav") + "room.wav\n0\n0\n0\n");
    fs::create_symlink(real / "many.cfg", beside / "many.cfg");
    auto many = load_configuration(beside / "many.cfg", {}, &sources);
    require(many.paths.size() == 2 && first(many) == .5f &&
                many.paths[1].impulse == many.paths[0].impulse &&
                watched(fs::absolute(beside / "many.cfg").lexically_normal()),
            "repeated IRs in a linked configuration");
    many.paths[0].impulse[0] = 0;
    require(many.paths[1].impulse[0] == .5f, "a repeated IR lost its own samples");

    // Name resolution looks ahead to group a file's channels. A bad name
    // later in the file must not hide an earlier decoding error.
    for (const bool missing : {true, false}) {
        const auto doc = detail::parse_configuration_text(cfg(missing ? "absent.wav" : "room.wav") +
                                                              "C:\\later.wav\n0\n0\n0\n",
                                                          beside / "many.cfg");
        auto graph = detail::configuration_graph(doc.configuration);
        std::size_t budget = 0;
        try {
            detail::decode_impulses(doc, graph, budget, detail::libsndfile_files());
            require(false, "a nonportable name was accepted");
        } catch (const detail::ConfigurationError& e) {
            require(e.code() == (missing ? "missing-asset" : "nonportable-path") &&
                        e.location().line == (missing ? 4u : 8u),
                    "wrong first IR error: " + std::string(e.what()));
        }
    }

    // Every level of a list: a linked list names a linked .cfg beside the real list.
    text_file(lists / "list.txt", "room.cfg\n");
    fs::create_symlink(real / "room.cfg", lists / "room.cfg");
    fs::create_symlink(lists / "list.txt", list_link / "list.txt");
    text_file(list_link / "room.cfg", cfg("../beside/room.wav"));
    require(first(load_configuration(list_link / "list.txt", {})) == .5f,
            "a linked list's entries, and their IRs, resolve beside the real files");

    // An absolute name is used as it is.
    text_file(real / "absolute.cfg", cfg(fs::absolute(beside / "room.wav").string()));
    fs::create_symlink(real / "absolute.cfg", list_link / "absolute.cfg");
    require(first(load_configuration(list_link / "absolute.cfg", {})) == .25f,
            "an absolute IR name is unchanged");

    // No fallback: an IR only beside the link is not found, and the message
    // says where names are looked for.
    text_file(real / "missing.cfg", cfg("only-beside.wav"));
    fs::create_symlink(real / "missing.cfg", beside / "missing.cfg");
    std::string why;
    try {
        load_configuration(beside / "missing.cfg", {});
    } catch (const std::exception& e) {
        why = detail::advice_text(detail::advice_of(e));
    }
    require(why.find("not found") != std::string::npos &&
                why.find("not to the link") != std::string::npos &&
                why.find((real / "missing.cfg").filename().string()) != std::string::npos,
            "an IR only beside the link is not found, and the link is explained: " + why);
#endif
}

void run(const fs::path& dir) {
    container_tests(dir);
    raw_encoding_tests(dir);
    dither_tests(dir);
    quantizer_tests(dir);
    const auto closed_stream = [](auto operation) {
        try {
            operation();
        } catch (const std::logic_error&) {
            return;
        }
        throw std::runtime_error("expected a closed stream");
    };
    const std::vector<float> samples{-1, 1, -.5f, .5f, 0, .125f, -.75f, .75f};
    for (auto format : {wav_float, wav_pcm8, wav_pcm16, wav_pcm24, wav_pcm32, raw_float}) {
        const auto p = dir / "roundtrip.audio";
        {
            AudioWriter opened(p, {48000, 2}, format);
            opened.write(std::span<const float>(samples).first(2));
            AudioWriter w(std::move(opened));
            require(opened.clipped_samples().empty(), "moved writer has no clipping counts");
            closed_stream([&] { opened.write(samples); });
            opened.close();
            opened = std::move(w);
            require(w.clipped_samples().empty(), "writer after move assignment");
            closed_stream([&] { w.write(samples); });
            opened.write(std::span<const float>(samples).subspan(2));
            w = std::move(opened);
            w.close();
            w.close();
            rejects([&] { w.write(samples); });
        }
        AudioReader opened(p,
                           format == raw_float ? std::optional<RawSpec>({48000, 2}) : std::nullopt);
        AudioReader r(std::move(opened));
        const auto check_moved = [&](AudioReader& source) {
            require(source.info().channels == 0 && source.info().sample_rate == 0 &&
                        !source.declared_frames(),
                    "moved reader has no metadata");
            closed_stream([&] { source.read({}); });
            source.close();
        };
        check_moved(opened);
        require(r.info().sample_rate == 48000 && r.info().channels == 2, "metadata roundtrip");
        std::vector<float> result(12, 99);
        require(r.read(std::span<float>(result).first(6)) == 3, "chunk read");
        opened = std::move(r);
        check_moved(r);
        require(opened.read(std::span<float>(result).subspan(6)) == 1, "short final read");
        r = std::move(opened);
        std::vector<float> eof_buffer(2);
        require(r.read(eof_buffer) == 0, "EOF");
        for (std::size_t i = 0; i < samples.size(); ++i)
            if (std::abs(result[i] - samples[i]) >= (format == wav_pcm8 ? .008f : .00004f))
                throw std::runtime_error("sample roundtrip sample type=" +
                                         std::to_string(static_cast<int>(format.sample)) +
                                         " index=" + std::to_string(i) +
                                         " got=" + std::to_string(result[i]));
        rejects([&] { r.read(std::span<float>(result).first(3)); });
        r.close();
        r.close();
        rejects([&] { r.read(result); });
    }
    for (auto format : {wav_pcm8, wav_pcm16, wav_pcm24, wav_pcm32}) {
        const auto p = dir / "clip.wav";
        {
            AudioWriter w(p, {48000, 1}, format);
            const std::vector<float> x{-2, -1, 1, 2};
            w.write(x);
            w.close();
        }
        AudioReader r(p);
        std::vector<float> x(4);
        require(r.read(x) == 4, "clip frames");
        const float top = format == wav_pcm8 ? .99f : .9999f;
        require(x[0] <= -top && x[1] <= -top && x[2] >= top && x[3] >= top,
                "PCM clipping endpoints");
    }
    rejects([&] { AudioReader r(dir / "missing.wav"); });
    rejects([&] { AudioReader r("-"); });
    rejects([&] { AudioWriter w("-", {48000, 1}, wav_float); });
    rejects([&] { AudioWriter w(dir / "bad.wav", {0, 1}, wav_float); });
    rejects([&] { AudioWriter w(dir / "bad.wav", {48000, 0}, wav_float); });
    {
        AudioWriter w(dir / "invalid.wav", {48000, 2}, wav_float);
        std::vector<float> x(3);
        rejects([&] { w.write(x); });
        x.resize(2);
        x[0] = std::numeric_limits<float>::infinity();
        rejects([&] { w.write(x); });
    }
    wave(dir / fs::path(u8"ir ü.wav"), 48000, 2, {1, .5f, .25f, -.25f, 0, .125f});
    const auto diagonal = load_configuration(dir / fs::path(u8"ir ü.wav"), 48000, 2);
    require(diagonal.paths.size() == 2 && diagonal.paths[1].inputs[0].channel == 1 &&
                diagonal.paths[1].impulse[2] == .125f,
            "diagonal audio IR");
    rejects([&] { load_configuration(dir / fs::path(u8"ir ü.wav"), 44100, 2); });
    rejects([&] { load_configuration(dir / fs::path(u8"ir ü.wav"), 48000, 1); });
    const std::string valid = "48000 2 2 3 // header comment\n0.04 1\n0 .02\nir ü.wav // relative "
                              "path\n1\n-0 1.5\n0 -1\n";
    text_file(dir / "good.cfg", valid);
    const auto cfg = load_configuration(dir / "good.cfg", 48000, 2);
    require(cfg.channel_mask == 3 && cfg.input_delays == std::vector<std::size_t>({1, 48}) &&
                cfg.output_delays == std::vector<std::size_t>({0, 0}),
            "delay truncation");
    require(cfg.paths[0].impulse == std::vector<float>({.5f, -.25f, .125f}), "filter channel");
    require(cfg.paths[0].inputs[0].gain == -1 && cfg.paths[0].inputs[1].gain == .5f &&
                cfg.paths[0].outputs[1].gain == -1,
            "signed route fractions");
    std::vector<fs::path> provenance;
    load_configuration(dir / "good.cfg", 48000, 2, &provenance);
    require(provenance.size() == 2 && provenance[0] == fs::weakly_canonical(dir / "good.cfg") &&
                provenance[1] == fs::weakly_canonical(dir / fs::path(u8"ir ü.wav")),
            "configuration source provenance");
    fs::create_directory(dir / "irs");
    fs::create_directory(dir / "configs");
    wave(dir / "irs" / fs::path(u8"ir ü.wav"), 48000, 1, {1, .5f, -.25f});
    for (const auto& name : {"..\\irs\\ir ü.wav", "../irs/ir ü.wav", "..\\irs/ir ü.wav"}) {
        text_file(dir / "configs" / "windows.cfg",
                  "48000 1 1 0\n0\n0\n" + std::string(name) + "\n0\n0\n0\n");
        text_file(dir / "windows-list.txt", "configs\\windows.cfg\n");
        std::vector<fs::path> sources;
        const auto imported = load_configuration(dir / "windows-list.txt", 48000, 1, &sources);
        require(imported.paths[0].impulse == std::vector<float>({1, .5f, -.25f}),
                "Windows/mixed separators in configs and lists");
        require(sources.back() == fs::weakly_canonical(dir / "irs" / fs::path(u8"ir ü.wav")),
                "normalized Windows path provenance");
    }
#ifndef _WIN32
    for (const auto& name :
         {"C:\\irs\\ir.wav", "C:ir.wav", "\\\\server\\share\\ir.wav", "\\irs\\ir.wav"}) {
        text_file(dir / "windows-list.txt", std::string(name) + "\n");
        bool diagnosed = false;
        try {
            load_configuration(dir / "windows-list.txt");
        } catch (const std::runtime_error& e) {
            diagnosed =
                std::string(e.what()).find("Windows drive/rooted paths") != std::string::npos;
        }
        require(diagnosed, "nonportable Windows absolute paths need an actionable diagnostic");
    }
#endif
    for (const auto& bad :
         {"48000 999999999 2 0\n", "0 1 1 0\n0\n0\nir ü.wav\n0\n0\n0\n",
          "48000 1 1 0\n-1\n0\nir ü.wav\n0\n0\n0\n", "48000 1 1 0\nnan\n0\nir ü.wav\n0\n0\n0\n",
          "48000 1 1 0\n0\n0\nir ü.wav\n2\n0\n0\n", "48000 1 1 0\n0\n0\nir ü.wav\n0\n1\n0\n",
          "48000 1 1 0\n0\n0\nir ü.wav\n0\n0\nnan\n", "48000 1 1 0\n0\n0\nir ü.wav\n0\n0\n",
          "48000 1 1 0 trailing\n0\n0\nir ü.wav\n0\n0\n0\n"}) {
        text_file(dir / "bad.cfg", bad);
        rejects([&] { load_configuration(dir / "bad.cfg"); });
    }
    wave(dir / "44100.wav", 44100, 1, {1});
    text_file(dir / "list.txt", "44100.wav\ngood.cfg\n");
    require(load_configuration(dir / "list.txt", 48000, 2).sample_rate == 48000, "list selection");
    rejects([&] { load_configuration(dir / "list.txt", 96000, 1); });
    // Selection by output channels, as the historical engine chose by output format.
    text_file(dir / "upmix.cfg", "48000 2 6 0\n0 0\n0 0 0 0 0 0\nir ü.wav\n0\n0\n0 1 2 3 4 5\n");
    text_file(dir / "outputs.txt", "44100.wav\nupmix.cfg\ngood.cfg\n");
    require(load_configuration(dir / "outputs.txt", ConfigurationSelection{48000, 2, 0})
                    .output_channels == 6,
            "unspecified outputs select the first entry");
    require(load_configuration(dir / "outputs.txt", ConfigurationSelection{48000, 2, 2})
                    .output_channels == 2,
            "select by output channels");
    require(load_configuration(dir / "outputs.txt", ConfigurationSelection{0, 0, 1}).sample_rate ==
                44100,
            "a sound file has as many outputs as inputs");
    rejects([&] { load_configuration(dir / "outputs.txt", ConfigurationSelection{48000, 2, 3}); });
    rejects([&] { load_configuration(dir / "outputs.txt", ConfigurationSelection{0, 0, 257}); });
    {
        // Selection failures explain what differs and what to change.
        const auto failure = [&](const fs::path& filter, ConfigurationSelection wanted) {
            try {
                load_configuration(filter, wanted);
            } catch (const std::runtime_error& e) {
                return std::string(e.what());
            }
            return std::string();
        };
        const auto has = [](const std::string& text, std::string_view part) {
            return text.find(part) != std::string::npos;
        };
        // EDGE-3: a mono IR file on stereo audio filters each channel, as
        // the configuration repeating it for each channel does (the one
        // Convolver's refusal used to print).
        wave(dir / "mono.wav", 48000, 1, {1, .5f});
        text_file(dir / "mono-each.cfg",
                  "48000 2 2 0\n0 0\n0 0\nmono.wav\n0\n0\n0\nmono.wav\n0\n1\n1\n");
        require(same_configuration(load_configuration(dir / "mono.wav", {48000, 2, 0}),
                                   load_configuration(dir / "mono-each.cfg")),
                "a mono IR file on stereo audio plays as the configuration repeating it");
        const auto mono_rate = failure(dir / "mono.wav", {44100, 2, 0});
        require(has(mono_rate, "its sample rate is 48000 Hz, not 44100 Hz") &&
                    !has(mono_rate, "input channel"),
                "a mono IR file at another rate is refused for its rate alone");
        // A mono configuration does the same, delays and gains included.
        text_file(dir / "mono.cfg", "48000 1 1 0\n1\n2\nmono.wav\n0\n0.5\n0\n");
        text_file(dir / "mono-cfg-each.cfg", "48000 3 3 0\n1 1 1\n2 2 2\nmono.wav\n0\n0.5\n0\n"
                                             "mono.wav\n0\n1.5\n1\nmono.wav\n0\n2.5\n2\n");
        require(same_configuration(load_configuration(dir / "mono.cfg", {48000, 3, 3}),
                                   load_configuration(dir / "mono-cfg-each.cfg")),
                "a mono configuration plays on each channel with its delays and gains");
        // An exact match anywhere in a list wins over a default routing.
        wave(dir / "stereo.wav", 48000, 2, {1, 1, .25f, .75f});
        text_file(dir / "mono-first.txt", "mono.wav\nstereo.wav\n");
        require(load_configuration(dir / "mono-first.txt", {48000, 2, 0}).paths.size() == 2 &&
                    load_configuration(dir / "mono-first.txt", {48000, 2, 0}).paths[1].impulse ==
                        std::vector<float>({1, .75f}),
                "a list's exact entry wins over an earlier mono one");
        require(load_configuration(dir / "mono-first.txt", {48000, 1, 0}).paths.size() == 1,
                "a list's mono entry plays on mono audio");
        // True stereo: a four-channel IR file on two channels, in the order
        // left to left, left to right, right to left, right to right.
        wave(dir / "hall.wav", 48000, 4, {1, 2, 3, 4, .5f, .25f, .125f, .0625f});
        text_file(dir / "hall.cfg", "48000 2 2 0\n0 0\n0 0\nhall.wav\n0\n0\n0\nhall.wav\n1\n0\n"
                                    "1\nhall.wav\n2\n1\n0\nhall.wav\n3\n1\n1\n");
        require(same_configuration(load_configuration(dir / "hall.wav", {48000, 2, 0}),
                                   load_configuration(dir / "hall.cfg")),
                "a four-channel IR file on stereo audio plays as true stereo");
        require(load_configuration(dir / "hall.wav", {48000, 4, 0}).paths[1].inputs[0].channel == 1,
                "a four-channel IR file on four channels filters each channel");
        rejects([&] { load_configuration(dir / "hall.wav", {48000, 3, 0}); });
        {
            // PERF-44: a file that is no list is read once, also when it
            // plays by a default routing; a list is read again only when
            // one of its entries could play that way.
            const detail::SoundFiles counting{counted_open, detail::libsndfile_files().open_raw,
                                              detail::libsndfile_files().recognised};
            const auto opens = [&](const fs::path& filter, ConfigurationSelection wanted) {
                sound_files_opened = 0;
                try {
                    (void)detail::load_configuration(filter, wanted, counting);
                } catch (const std::runtime_error&) {
                }
                return sound_files_opened;
            };
            require(opens(dir / "hall.wav", {48000, 2, 0}) == 1 &&
                        opens(dir / "mono.wav", {48000, 2, 0}) == 1 &&
                        opens(dir / "hall.wav", {48000, 3, 0}) == 1,
                    "an IR file played by a default routing, or refused, is opened twice");
            // The list itself is tried as a sound file too.
            text_file(dir / "two-rates.txt", "mono.wav\nstereo.wav\n");
            require(opens(dir / "two-rates.txt", {44100, 2, 0}) == 3,
                    "a list no entry of which can play is read twice");
            text_file(dir / "no-exact.txt", "hall.wav\nmono.wav\n");
            require(opens(dir / "no-exact.txt", {48000, 2, 0}) == 5,
                    "a list whose entry plays by a default routing is not read again");
        }
        rejects([&] { load_configuration(dir / "stereo.wav", {48000, 4, 0}); });
        // Only an IR file used directly: a four-channel configuration's
        // routing is its own.
        text_file(dir / "quad.cfg", "48000 4 4 0\n0 0 0 0\n0 0 0 0\nhall.wav\n0\n0\n0\n");
        rejects([&] { load_configuration(dir / "quad.cfg", {48000, 2, 0}); });
        // Ambisonics B-format is never taken for true stereo.
        // EDGE-16 (jrp's review of 7bd024f): in an RF64 or Wave64 file too,
        // and after 64 or more other chunks in a WAV.
        require(!detail::inspect_header(dir / "hall.wav").ambisonic, "hall.wav taken for B-format");
        auto b_format_names = convolver::test::b_format_files(dir);
        // PERF-40's review: damaged files libsndfile still reads.
        for (const auto& [name, form] :
             {std::pair{"b-format-fmt-past-end.rf64",
                        convolver::test::BFormatFile::rf64_format_past_end},
              std::pair{"b-format-short-riff.wav",
                        convolver::test::BFormatFile::riff_short_size}}) {
            convolver::test::b_format_wave(dir / name, form);
            b_format_names.emplace_back(name);
        }
        for (const auto& file : b_format_names) {
            const auto* name = file.c_str();
            require(detail::inspect_header(dir / name).ambisonic,
                    "the B-format marking is not recognised in " + file);
            const auto read = load_configuration(dir / name, {48000, 4, 0});
            require(read.paths.size() == 4 && read.paths[0].impulse == std::vector<float>({1, .5f}),
                    file + " does not read as four channels");
            const auto ambisonic = failure(dir / name, {48000, 2, 0});
            require(has(ambisonic, "Ambisonics B-format") && has(ambisonic, "true stereo"),
                    file + " on two channels does not say why it is not true stereo: " + ambisonic);
            // jrp's review of d6d03ec9 (EDGE-18): asked for 2 outputs as well,
            // it gives the same reason, not a remedy that would not help.
            const auto both = failure(dir / name, {48000, 2, 2});
            require(has(both, "Ambisonics B-format") && !has(both, "--output-channels"),
                    file + " on 2 in, 2 out suggests dropping --output-channels: " + both);
        }
        // EDGE-18: equal counts that the file does not have get the input
        // advice alone; unequal ones still name --output-channels; and a
        // four-channel file asked for 2 in and 4 out is told the outputs are
        // what stop true stereo, not to use the file it already is.
        require(!has(failure(dir / "hall.wav", {48000, 3, 3}), "--output-channels"),
                "a four-channel file on 3 in, 3 out suggests dropping --output-channels");
        require(has(failure(dir / "stereo.wav", {48000, 2, 4}), "omit --output-channels"),
                "a stereo file on 2 in, 4 out no longer suggests omitting --output-channels");
        const auto quad = failure(dir / "hall.wav", {48000, 2, 4});
        require(has(quad, "has two outputs, not 4") && has(quad, "Ask for 2 output channels") &&
                    !has(quad, "a four-channel true-stereo file"),
                "a four-channel file on 2 in, 4 out is not told the outputs stop true stereo: " +
                    quad);
        // jrp's review of a404df0: a list's B-format entry says so too, and a
        // list refused for unequal counts claims no default routing.
        text_file(dir / "b-format-list.txt", "b-format.wav\nstereo.wav\n");
        const auto ambisonic_list = failure(dir / "b-format-list.txt", {44100, 2, 0});
        require(has(ambisonic_list, "b-format.wav") &&
                    has(ambisonic_list, "marks it as Ambisonics B-format"),
                "a list's B-format entry does not say why it is not true stereo");
        // Nor B-format, where true stereo could not apply either (review
        // of a044d1d).
        for (const auto& name : {"b-format.wav", "b-format-list.txt"})
            require(!has(failure(dir / name, {48000, 2, 6}), "B-format"),
                    "B-format named as the reason on 2 in, 6 out");
        const auto unequal = failure(dir / "mono-first.txt", {48000, 2, 6});
        require(!has(unequal, "one input and one output") && !has(unequal, "true stereo"),
                "a list refused for 2 in, 6 out claims a default routing");
        require(has(failure(dir / "b-format-list.txt", {44100, 2, 2}), "one input and one output"),
                "a list refused for 2 in, 2 out does not name the default routings");
        // The layout used, for the command line's note.
        auto layout = detail::FilterLayout::as_is;
        detail::load_configuration(dir / "hall.wav", {48000, 2, 0}, detail::libsndfile_files(),
                                   {.chosen_layout = &layout});
        require(layout == detail::FilterLayout::true_stereo, "the true-stereo layout is reported");
        detail::load_configuration(dir / "mono.wav", {48000, 2, 0}, detail::libsndfile_files(),
                                   {.chosen_layout = &layout});
        require(layout == detail::FilterLayout::each_channel,
                "the each-channel layout is reported");
        // A plug-in keeps a mono filter as it is, to lay out when it starts.
        require(detail::load_configuration(dir / "mono.wav", {48000, 2, 2},
                                           detail::libsndfile_files(), {.plugin = true})
                        .input_channels == 1,
                "a plug-in keeps a mono filter as it is");
        const auto rate = failure(dir / "good.cfg", {44100, 2, 0});
        require(has(rate, "is a configuration for 48000 Hz audio with 2 input channels") &&
                    has(rate, "its sample rate is 48000 Hz, not 44100 Hz") &&
                    has(rate, "never resamples"),
                "configuration rate mismatch explains resampling");
        const auto outputs = failure(dir / "outputs.txt", {48000, 2, 3});
        require(has(outputs, "none of the 3 filters in the configuration list") &&
                    has(outputs, "upmix.cfg (configuration, 48000 Hz, 2 in, 6 out): it produces 6 "
                                 "output channels, not 3") &&
                    has(outputs, "44100.wav (IR file, 44100 Hz, 1 channel)") &&
                    has(outputs, "none produces 3 output channels"),
                "list mismatch lists each entry and the missing property");
        const auto unrated = failure(dir / "outputs.txt", {96000, 0, 0});
        require(has(unrated, "No entry is for 96000 Hz") &&
                    has(unrated, "convert the audio to 44100 Hz or 48000 Hz"),
                "list rate mismatch names the rates available");
        // PLUG-25's sentence is for plug-in hosts only.
        require(!has(unrated, "exports at"), "the command line names a host's export rate");
    }
    text_file(dir / "unrelated.cfg", "44100 1 1 0\n0\n0\nmissing-unused.wav\n0\n0\n0\n");
    text_file(dir / "list.txt", "unrelated.cfg\ngood.cfg\n");
    require(load_configuration(dir / "list.txt", 48000, 2).sample_rate == 48000,
            "skip unrelated configuration IR");
    wave(dir / "empty.wav", 48000, 1, {});
    rejects([&] { load_configuration(dir / "empty.wav"); });
    text_file(dir / "mismatch.cfg", "44100 1 1 0\n0\n0\nir ü.wav\n0\n0\n0\n");
    rejects([&] { load_configuration(dir / "mismatch.cfg"); });
    wave(dir / "short.wav", 48000, 1, {1});
    text_file(dir / "unequal.cfg", valid + "short.wav\n0\n-0.25 0.5 -1.0\n0\n");
    const auto unequal = load_configuration(dir / "unequal.cfg");
    require(unequal.paths[0].impulse.size() == 3 && unequal.paths[1].impulse.size() == 1 &&
                unequal.paths[1].inputs[0].gain == -.25f && unequal.paths[1].inputs[1].gain == .5f,
            "unequal IR extension and route fractions");
    text_file(dir / "a.txt", "b.txt\n");
    text_file(dir / "b.txt", "a.txt\n");
    rejects([&] { load_configuration(dir / "a.txt"); });
    text_file(dir / "garbage.wav", std::string("RIFF\0\1\2\3", 8));
    rejects([&] { load_configuration(dir / "garbage.wav"); });
    text_file(dir / "truncated.raw", "12345");
    rejects([&] { AudioReader r(dir / "truncated.raw", RawSpec{48000, 2}); });
    text_file(dir / "nonfinite.raw", std::string("\0\0\xc0\x7f", 4));
    rejects([&] {
        AudioReader r(dir / "nonfinite.raw", RawSpec{48000, 1});
        std::vector<float> x(1);
        r.read(x);
    });
    const unsigned char nan_wave[] = {'R',  'I',  'F', 'F', 40, 0,    0, 0, 'W', 'A', 'V',  'E',
                                      'f',  'm',  't', ' ', 16, 0,    0, 0, 3,   0,   1,    0,
                                      0x80, 0xbb, 0,   0,   0,  0xee, 2, 0, 4,   0,   32,   0,
                                      'd',  'a',  't', 'a', 4,  0,    0, 0, 0,   0,   0xc0, 0x7f};
    text_file(dir / "nonfinite.wav",
              std::string(reinterpret_cast<const char*>(nan_wave), sizeof nan_wave));
    rejects([&] { load_configuration(dir / "nonfinite.wav"); });
    {
        const auto p = dir / "truncated.wav";
        AudioWriter w(p, {48000, 1}, wav_pcm16);
        std::vector<float> x{1, .5f, 0};
        w.write(x);
        w.close();
        fs::resize_file(p, fs::file_size(p) - 1);
        rejects([&] {
            AudioReader r(p);
            std::vector<float> y(5);
            r.read(y);
        });
    }
    {
        const auto p = dir / "bad-alignment.wav";
        auto bytes = std::string(reinterpret_cast<const char*>(nan_wave), sizeof nan_wave);
        bytes[40] = 3;
        text_file(p, bytes);
        rejects([&] { AudioReader r(p); });
    }
    {
        const auto p = dir / "odd-metadata.wav";
        auto bytes = std::string(reinterpret_cast<const char*>(nan_wave), sizeof nan_wave);
        bytes[46] = std::bit_cast<char>(std::uint8_t{0x80});
        bytes[47] = char(0x3f);
        bytes.insert(12, std::string("JUNK\3\0\0\0abc\0", 12));
        bytes[4] = 52;
        text_file(p, bytes);
        AudioReader r(p);
        std::vector<float> x(1);
        require(r.read(x) == 1 && x[0] == 1, "odd-sized RIFF chunk padding");
    }
    {
        // IO-10: two layouts that break RIFF's rules are read, because
        // libsndfile, FFmpeg and macOS's reader take them and common writers
        // produce them: a last chunk of odd length without its pad byte
        // (Python's wave module), and sizes that were never filled in
        // (FFmpeg writing to a pipe). A mono 24-bit file whose frame n
        // holds (n + 1) / 128, from the builder the AudioToolbox tests
        // share (riff_wave.hpp, CI-66).
        const auto& layout = convolver::test::pcm24_layout;
        const auto reads = [&](const fs::path& p, std::size_t frames, const char* what) {
            AudioReader r(p);
            std::vector<float> x(frames + 3);
            const auto got = r.read(x);
            bool same = got == frames;
            for (std::size_t n = 0; same && n < frames; ++n)
                same = x[n] == convolver::test::pcm24_layout_sample(n);
            require(same, what);
            // As a filter too: it was reported as neither a configuration
            // nor a sound file.
            const auto c = load_configuration(p);
            require(c.sample_rate == 48000 && c.paths.size() == 1 &&
                        c.paths[0].impulse.size() == frames &&
                        c.paths[0].impulse[0] == convolver::test::pcm24_layout_sample(0),
                    what);
        };
        // Refused by the reader, and as a filter.
        const auto refused = [&](const fs::path& p, const char* what) {
            for (const bool filter : {false, true}) {
                bool threw = false;
                try {
                    if (filter)
                        load_configuration(p);
                    else
                        AudioReader r(p);
                } catch (const std::exception&) {
                    threw = true;
                }
                require(threw, what);
            }
        };
        constexpr std::uint32_t unknown = 0xffffffff;
        // Five frames are 15 bytes, so the data chunk needs a pad byte.
        // Python's wave module leaves it out, of the file and of the RIFF size.
        text_file(dir / "unpadded.wav", layout(5, 36 + 15, 15, ""));
        reads(dir / "unpadded.wav", 5, "a last chunk without its pad byte");
        text_file(dir / "padded.wav", layout(5, 36 + 16, 15, std::string(1, '\0')));
        reads(dir / "padded.wav", 5, "a last chunk with its pad byte");
        // The pad byte written but not counted.
        text_file(dir / "uncounted-pad.wav", layout(5, 36 + 15, 15, std::string(1, '\0')));
        reads(dir / "uncounted-pad.wav", 5, "a pad byte the RIFF size leaves out");
        // Counted but not there: the file is one byte short of what it says.
        text_file(dir / "counted-pad.wav", layout(5, 36 + 16, 15, ""));
        refused(dir / "counted-pad.wav", "a file one pad byte short of its RIFF size is refused");
        // An even chunk one byte past the RIFF size is not a missing pad byte.
        text_file(dir / "overrun.wav", layout(4, 36 + 11, 12, ""));
        refused(dir / "overrun.wav", "an even chunk that overruns the RIFF size is refused");
        // Sizes never filled in, as FFmpeg writes WAV to a pipe: the audio
        // runs to the end of the file (IO-11).
        text_file(dir / "unsized.wav", layout(4, unknown, unknown, ""));
        reads(dir / "unsized.wav", 4, "sizes a writer could not fill in");
        // A real data size in such a file, and a chunk after the data.
        text_file(dir / "unsized-riff.wav",
                  layout(4, unknown, 12, std::string("LIST\4\0\0\0INFO", 12)));
        reads(dir / "unsized-riff.wav", 4, "an unfilled RIFF size over a real data size");
        // A writer stopped half way leaves the same header. Cut between two
        // frames, its file cannot be told from a whole one, and is read as
        // one: here six frames of which four reached the file.
        {
            auto stopped = layout(6, unknown, unknown, "");
            stopped.resize(stopped.size() - 6);
            text_file(dir / "unsized-stopped.wav", stopped);
        }
        reads(dir / "unsized-stopped.wav", 4, "an unsized file that stops between two frames");
        // Cut inside a frame, it is refused.
        {
            auto cut = layout(4, unknown, unknown, "");
            cut.resize(cut.size() - 2);
            text_file(dir / "unsized-cut.wav", cut);
        }
        refused(dir / "unsized-cut.wav", "an unsized file cut off inside a frame is refused");
        // An odd number of bytes of audio is read like any other: five
        // frames, whichever size was left unfilled, with or without the pad
        // byte a real data size calls for.
        text_file(dir / "unsized-odd.wav", layout(5, unknown, unknown, ""));
        reads(dir / "unsized-odd.wav", 5, "an unsized file with an odd data length");
        text_file(dir / "unsized-riff-odd.wav", layout(5, unknown, 15, ""));
        reads(dir / "unsized-riff-odd.wav", 5, "an odd real data size under an unfilled RIFF size");
        text_file(dir / "unsized-riff-odd-padded.wav",
                  layout(5, unknown, 15, std::string(1, '\0')));
        reads(dir / "unsized-riff-odd-padded.wav", 5, "the same with its pad byte");
        // What the check returns for such a file is what its header should
        // have said: written over the unfilled sizes, in one piece or in
        // pieces of any length from any offset, it gives the file a writer
        // that could go back would have written. macOS's reader is shown the
        // file so. A file with its sizes returns nothing.
        {
            const auto sized = [&](const fs::path& p, std::size_t step) {
                const auto header = detail::inspect_header(p);
                header.check();
                const auto& sizes = header.unsized;
                std::ifstream in(p, std::ios::binary);
                std::string bytes((std::istreambuf_iterator<char>(in)), {});
                if (!sizes)
                    return std::string("has its sizes");
                for (std::size_t at = 0; at < bytes.size(); at += step)
                    detail::fill_in_sizes(
                        *sizes, at,
                        std::span(reinterpret_cast<unsigned char*>(bytes.data()) + at,
                                  std::min(step, bytes.size() - at)));
                return bytes;
            };
            for (const std::size_t step : {std::size_t{1}, std::size_t{3}, std::size_t{4096}}) {
                require(sized(dir / "unsized-odd.wav", step) == layout(5, 36 + 15, 15, ""),
                        "both sizes filled in");
                require(sized(dir / "unsized.wav", step) == layout(4, 36 + 12, 12, ""),
                        "both sizes filled in, even");
                require(sized(dir / "unsized-riff.wav", step) ==
                            layout(4, 36 + 12 + 12, 12, std::string("LIST\4\0\0\0INFO", 12)),
                        "the RIFF size alone filled in");
            }
            require(sized(dir / "unpadded.wav", 1) == "has its sizes",
                    "a sized file is left alone");
        }
        // What a refusal says, for the two below that are told apart.
        const auto says = [&](const fs::path& p, std::initializer_list<const char*> parts,
                              const char* what) {
            std::string message;
            try {
                AudioReader r(p);
            } catch (const std::exception& e) {
                message = e.what();
            }
            for (const char* part : parts)
                require(message.find(part) != std::string::npos, what);
        };
        // An unfilled data size under a RIFF size that was filled in is only
        // a chunk that runs past the end, as is that size on another chunk,
        // with or without a RIFF size. Sizes of zero, from which libsndfile
        // reads no frames at all, are no better.
        text_file(dir / "unsized-data.wav", layout(5, 36 + 15, unknown, ""));
        refused(dir / "unsized-data.wav", "an unfilled data size under a real RIFF size");
        // It is told that it is cut short, not that it is too long.
        says(dir / "unsized-data.wav", {"truncated RIFF/WAVE chunk", "damaged or incomplete"},
             "an unfilled data size under a real RIFF size is reported as cut short");
        text_file(dir / "unsized-list.wav",
                  layout(4, 36 + 12 + 8, 12, std::string("LIST\xff\xff\xff\xff", 8)));
        refused(dir / "unsized-list.wav", "a chunk after the data that overruns is refused");
        text_file(dir / "unsized-riff-list.wav",
                  layout(4, unknown, 12, std::string("LIST\xff\xff\xff\xff", 8)));
        refused(dir / "unsized-riff-list.wav", "the same under an unfilled RIFF size");
#ifndef _WIN32
        // A file as long as an unfilled RIFF size says, 4 GiB, or longer: the
        // size is then a size like any other, and libsndfile would read the
        // audio only that far, so the file is refused, with its own advice.
        // The file is sparse and takes no room, and the check reads only its
        // headers. Not on Windows, where such a file is written out in full.
        text_file(dir / "unsized-4gib.wav", layout(4, unknown, unknown, ""));
        fs::resize_file(dir / "unsized-4gib.wav", (std::uintmax_t{1} << 32) + 8);
        says(dir / "unsized-4gib.wav", {"never filled in", "4 GiB or longer", "to a pipe", "RF64"},
             "an unsized file of 4 GiB or more is refused and says so");
        fs::remove(dir / "unsized-4gib.wav");
#endif
        text_file(dir / "zero-sizes.wav", layout(5, 0, 0, ""));
        refused(dir / "zero-sizes.wav", "sizes of zero with data after them are refused");
    }
    {
        // Out-of-range metadata in a file is a data error (runtime_error), so list
        // traversal and inspection diagnose it instead of failing as a caller error.
        auto bytes = std::string(reinterpret_cast<const char*>(nan_wave), sizeof nan_wave);
        bytes[27] = 1; // Sample rate 0x0100bb80.
        text_file(dir / "rate.wav", bytes);
        bool data_error = false;
        try {
            AudioReader r(dir / "rate.wav");
        } catch (const std::invalid_argument&) {
        } catch (const std::runtime_error&) {
            data_error = true;
        }
        require(data_error, "out-of-range file sample rate is a runtime_error");
    }
    text_file(dir / "huge.cfg", std::string(1024 * 1024 + 1, 'x'));
    rejects([&] { load_configuration(dir / "huge.cfg"); });
    for (int i = 0; i < 17; ++i)
        text_file(dir / ("depth" + std::to_string(i)), "depth" + std::to_string(i + 1) + "\n");
    rejects([&] { load_configuration(dir / "depth0"); });
    {
        // Diagnostics name the physical line/column and the list include chain.
        auto message = [](const fs::path& p) -> std::string {
            try {
                load_configuration(p, 48000, 1);
            } catch (const std::exception& e) {
                return e.what();
            }
            throw std::runtime_error("expected configuration rejection");
        };
        auto contains = [](const std::string& text, const std::string& part) {
            return text.find(part) != std::string::npos;
        };
        text_file(dir / "located.cfg",
                  "\xef\xbb\xbf// c\n\n48000 1 1 0\n0\n0\n\nir.wav\n0\n 1\n0\n");
        require(
            contains(message(dir / "located.cfg"), "located.cfg:9:2: route channel out of range"),
            "physical line/column after BOM, comments and blank lines");
        fs::create_directory(dir / "nest");
        text_file(dir / "nest" / "broken.cfg", "48000 1 1 0\n0\n0\nmissing-ir.wav\n0\n0\n0\n");
        text_file(dir / "nest" / "inner.txt", "// inner\nbroken.cfg\n");
        text_file(dir / "outer.txt", "44100.wav\nnest\\inner.txt\n");
        const auto chained = message(dir / "outer.txt");
        require(contains(chained, "broken.cfg:4:1: IR file 'missing-ir.wav'") &&
                    contains(chained, "inner.txt:2; included from ") &&
                    chained.substr(0, chained.find('\n')).ends_with("outer.txt:2"),
                "nested list failures carry the include chain");
#ifndef _WIN32
        text_file(dir / "drive.cfg", "48000 1 1 0\n0\n0\nD:\\filters\\irs\\ir ü.wav\n0\n0\n0\n");
        const auto drive = message(dir / "drive.cfg");
        require(contains(drive, "drive.cfg:4:1: Windows drive/rooted paths") &&
                    contains(drive, "Fix: A file exists at 'irs/ir ü.wav'"),
                "nonportable path diagnostics name the line and an existing replacement");
#endif
        // CFG-3: a name saved in Windows-1252 (ir_\xFC.wav for ir_u-umlaut.wav)
        // is reported as not UTF-8 on its line, with the likely cause and the
        // fix, for an IR file and for a list entry, not as a missing file.
        text_file(dir / "ansi.cfg", "48000 1 1 0\n0\n0\nir_\xfc.wav\n0\n0\n0\n");
        const auto ansi = message(dir / "ansi.cfg");
        require(contains(ansi, "ansi.cfg:4:1: the file name 'ir_\\xFC.wav' is not UTF-8 text") &&
                    contains(ansi, "byte 0xFC") && contains(ansi, "Windows-1252") &&
                    contains(ansi, "save it again as UTF-8") &&
                    contains(ansi, "the name on line 4 reads correctly") &&
                    !contains(ansi, "not found") && convolver::detail::valid_utf8(ansi),
                "a name that is not UTF-8 is not explained");
        text_file(dir / "ansi.txt", "// list\nfilter_\xe9.cfg\n");
        const auto entry = message(dir / "ansi.txt");
        require(
            contains(entry, "ansi.txt:2:1: the file name 'filter_\\xE9.cfg' is not UTF-8 text") &&
                contains(entry, "byte 0xE9"),
            "a list entry that is not UTF-8 is not explained");
        // A list entry that is not chosen may name an IR that is not there,
        // so a name that is not UTF-8 in it does not stop the list.
        wave(dir / "u8-ir.wav", 48000, 1, {1.0f});
        text_file(dir / "ansi44.cfg", "44100 1 1 0\n0\n0\nir_\xfc.wav\n0\n0\n0\n");
        text_file(dir / "good48.cfg", "48000 1 1 0\n0\n0\nu8-ir.wav\n0\n0\n0\n");
        text_file(dir / "ansi-first.txt", "ansi44.cfg\ngood48.cfg\n");
        require(load_configuration(dir / "ansi-first.txt", 48000, 1).sample_rate == 48000,
                "an unchosen entry's name that is not UTF-8 stops the list");
#if !defined(_WIN32) && !defined(__APPLE__)
        // On Linux a file with exactly those bytes in its name still loads, as
        // it did before. macOS file systems refuse such a name ("Illegal byte
        // sequence"), so no such file can exist there.
        const fs::path latin1 = dir / fs::path(std::string("ir_\xfc.wav"));
        wave(latin1, 48000, 1, {1.0f});
        require(load_configuration(dir / "ansi.cfg", 48000, 1).paths.size() == 1,
                "an existing file named by the same bytes no longer loads");
        fs::remove(latin1);
#endif
        // Overwrite protection sees every visited text file and referenced IR, including
        // unselected entries whose IRs are absent, in visiting order.
        std::vector<fs::path> sources;
        load_configuration(dir / "list.txt", 48000, 2, &sources);
        require(sources ==
                    std::vector<fs::path>{fs::weakly_canonical(dir / "list.txt"),
                                          fs::weakly_canonical(dir / "unrelated.cfg"),
                                          fs::weakly_canonical(dir / "missing-unused.wav"),
                                          fs::weakly_canonical(dir / "good.cfg"),
                                          fs::weakly_canonical(dir / fs::path(u8"ir ü.wav"))},
                "list provenance order");
        // Selection stops at the first match, so a later entry that cannot
        // be read does not stop the load; IO-25: the sources still name it
        // and every file the later entries name, missing ones too, so the
        // command line never writes over a filter the list plays elsewhere.
        text_file(dir / "later-broken.cfg", "48000 x\n");
        text_file(dir / "later.cfg", "44100 1 1 0\n0\n0\nlater-ir.wav\n0\n0\n0\n");
        text_file(dir / "early.txt", "good.cfg\nlater-broken.cfg\nlater.cfg\nlater-missing.cfg\n");
        require(
            load_configuration(dir / "early.txt", 48000, 2, &sources).sample_rate == 48000 &&
                sources == std::vector<fs::path>{fs::weakly_canonical(dir / "early.txt"),
                                                 fs::weakly_canonical(dir / "good.cfg"),
                                                 fs::weakly_canonical(dir / fs::path(u8"ir ü.wav")),
                                                 fs::weakly_canonical(dir / "later-broken.cfg"),
                                                 fs::weakly_canonical(dir / "later.cfg"),
                                                 fs::weakly_canonical(dir / "later-ir.wav"),
                                                 fs::weakly_canonical(dir / "later-missing.cfg")},
            "first-match early exit, with the later entries' files: " + [&] {
                std::string named;
                for (const auto& source : sources)
                    named += " " + source.string();
                return named;
            }());
    }
#ifndef _WIN32
    descriptor_tests();
    {
        const auto p = dir / "stdin-truncated.raw";
        text_file(p, "12345");
        const auto fd = open(p.c_str(), O_RDONLY);
        require(fd >= 0, "open redirected RAW input");
        Redirect redirect(0, fd);
        close(fd);
        rejects([&] {
            AudioReader r("-", RawSpec{48000, 1});
            std::vector<float> x(1);
            r.read(x);
            r.read(x);
        });
    }
    {
        const auto p = dir / "close-error.wav";
        AudioWriter w(p, {48000, 1}, wav_float);
        std::vector<float> x{1};
        w.write(x);
        const int readonly = open(p.c_str(), O_RDONLY);
        require(readonly >= 0, "open close-error fixture");
        struct stat target{};
        require(fstat(readonly, &target) == 0, "stat close-error fixture");
        int writer_fd = -1;
        for (int fd = 3; fd < 256; ++fd) {
            struct stat candidate{};
            const int flags = fcntl(fd, F_GETFL);
            if (fd != readonly && flags >= 0 && (flags & O_ACCMODE) != O_RDONLY &&
                fstat(fd, &candidate) == 0 && candidate.st_dev == target.st_dev &&
                candidate.st_ino == target.st_ino) {
                writer_fd = fd;
                break;
            }
        }
        require(writer_fd >= 0 && dup2(readonly, writer_fd) >= 0, "inject header rewrite failure");
        close(readonly);
        rejects([&] { w.close(); });
    }
#endif
}
int main() {
    fs::path dir;
    try {
        dir = ::convolver::test::create_temp_folder("convolver-io");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    const auto failed = convolver::test::run_cases({
        {"run", [&] { run(dir); }},
        {"speaker_tests", [&] { speaker_tests(dir); }},
        {"sound_file_header_tests", [&] { sound_file_header_tests(dir); }},
        {"reader_advice_tests", [&] { reader_advice_tests(dir); }},
        {"shared_filter_files", [&] { shared_filter_files(dir); }},
        {"linked_configurations", [&] { linked_configurations(dir); }},
        {"wave64_tests", [&] { wave64_tests(dir); }},
        {"quantizer_memory_tests", quantizer_memory_tests},
        {"raw_block_tests", raw_block_tests},
    });
    std::error_code ec;
    fs::remove_all(dir, ec);
    if (failed)
        return 1;
    std::cout << "native I/O tests passed\n";
}
