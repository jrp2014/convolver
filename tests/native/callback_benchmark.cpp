// SPDX-License-Identifier: GPL-2.0-or-later
// Callback-level measurements for the costly moments as well as warmed
// throughput: the host callback size is chosen independently of the partition
// size, and startup, reset and live replacement are timed through
// HostProcessor, as the plug-ins drive the engine. The load scenario times
// load_configuration on a crossover that names one multichannel file per path.
// PERF-15: --filter decaying uses the load-timing tests' filter shape (noise
// fading at 35 dB a second, so a long one reaches the subnormal range), and
// --thread-denormals sets the calling thread's flush mode as a host might
// leave it; processing should cost the same either way. PERF-35: --layout
// each plays one mono filter on every channel, as a host does for a mono
// filter on a wider track, and prepared_mib is the heap the processor holds
// after preparation where the platform reports it (glibc, macOS). EDGE-5: the
// state scenario encodes what a project would save for the filter and gives
// its size, in a run of its own so that no other run's peak memory holds it.
#include "convolver/engine.hpp"
#include "convolver/host.hpp"
#include "convolver/io.hpp"
#include "denormals.hpp"
#include "kernels.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#if defined(__APPLE__)
#include <malloc/malloc.h>
#elif defined(__GLIBC__)
#include <malloc.h>
#endif

namespace {
using Clock = std::chrono::steady_clock;
// Bytes of heap in use, or -1 where the platform does not say.
double heap_in_use() {
#if defined(__APPLE__)
    malloc_statistics_t stats{};
    malloc_zone_statistics(nullptr, &stats);
    return static_cast<double>(stats.size_in_use);
#elif defined(__GLIBC__)
    const auto info = mallinfo2();
    return static_cast<double>(info.uordblks + info.hblkhd);
#else
    return -1;
#endif
}
double microseconds(Clock::duration d) {
    return std::chrono::duration<double, std::micro>(d).count();
}
struct Options {
    std::string scenario = "warm", layout = "matrix", filter = "noise",
                thread_denormals = "gradual";
    std::size_t taps = 65536, inputs = 6, outputs = 6, block = 256, callback = 64;
    double seconds = 2;
};
const char* usage =
    "usage: convolver_callback_benchmark [--scenario warm|startup|reset|replace|load|state]\n"
    "  [--taps N] [--inputs N] [--outputs N] [--layout diagonal|matrix|crossover|each]\n"
    "  [--block B] [--callback FRAMES] [--seconds S] [--filter noise|decaying]\n"
    "  [--thread-denormals gradual|flush]\n"
    "warm: callbacks after the history is full. startup: the first callbacks of a new\n"
    "processor. reset: reset() and the callbacks after it. replace: prepare, publish and\n"
    "the callbacks after it. Each costly-moment scenario times the callbacks that cover\n"
    "the filter length plus two blocks, repeated for the given seconds. load: decode a\n"
    "crossover whose paths each name a channel of one outputs-channel WAV file.\n"
    "state: the size in bytes of the plug-in state that saves the filter.\n"
    "each: one mono filter on every channel (inputs and outputs equal).\n"
    "decaying: noise fading at 35 dB a second. --thread-denormals: the calling thread's\n"
    "subnormal mode while it runs (gradual: IEEE gradual underflow, the default; flush: flush "
    "to zero).";
Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; i += 2) {
        if (i + 1 >= argc)
            throw std::invalid_argument(usage);
        const std::string key = argv[i], value = argv[i + 1];
        if (key == "--scenario")
            o.scenario = value;
        else if (key == "--layout")
            o.layout = value;
        else if (key == "--taps")
            o.taps = std::stoul(value);
        else if (key == "--inputs")
            o.inputs = std::stoul(value);
        else if (key == "--outputs")
            o.outputs = std::stoul(value);
        else if (key == "--block")
            o.block = std::stoul(value);
        else if (key == "--callback")
            o.callback = std::stoul(value);
        else if (key == "--seconds")
            o.seconds = std::stod(value);
        else if (key == "--filter")
            o.filter = value;
        else if (key == "--thread-denormals")
            o.thread_denormals = value;
        else
            throw std::invalid_argument(usage);
    }
    if (!o.taps || !o.inputs || !o.outputs || !o.callback || !std::isfinite(o.seconds) ||
        o.seconds <= 0 || o.seconds > 600 || (o.filter != "noise" && o.filter != "decaying") ||
        (o.thread_denormals != "gradual" && o.thread_denormals != "flush") ||
        (o.layout == "each" && o.inputs != o.outputs))
        throw std::invalid_argument(usage);
    return o;
}
std::uint32_t state = 12345;
float random_value() {
    state = 1664525 * state + 1013904223;
    return float(state >> 8) / 16777216.f - .5f;
}
bool connected(const Options& o, std::size_t in, std::size_t out) {
    if (o.layout == "diagonal" || o.layout == "each")
        return in == out;
    if (o.layout == "crossover")
        return out % o.inputs == in;
    if (o.layout == "matrix")
        return true;
    throw std::invalid_argument(usage);
}
convolver::Configuration configuration(Options o, float scale) {
    if (o.layout == "each")
        o.inputs = o.outputs = 1; // Laid out on each channel by playback().
    convolver::Configuration config{48000, o.inputs, o.outputs, 0, {}, {}, {}};
    for (std::size_t in = 0; in < o.inputs; ++in)
        for (std::size_t out = 0; out < o.outputs; ++out) {
            if (!connected(o, in, out))
                continue;
            convolver::FilterPath path;
            path.inputs = {{in, 1}};
            path.outputs = {{out, 1}};
            path.impulse.resize(o.taps);
            // -35 dB a second at 48 kHz, as in tests/plugins/load_timing.cpp.
            const double decay = o.filter == "decaying" ? -1 / (0.25 * 48000) : 0;
            for (std::size_t t = 0; t < o.taps; ++t)
                path.impulse[t] =
                    static_cast<float>(random_value() * scale * std::exp(decay * double(t)));
            config.paths.push_back(std::move(path));
        }
    return config;
}
convolver::HostPlayback playback(const Options& o, float scale) {
    auto p = convolver::filter_playback(configuration(o, scale));
    if (o.layout == "each")
        p.each_channel = o.inputs;
    return p;
}
struct Callbacks {
    std::vector<double> us;
    double frames = 0, total_us = 0;
    void add(double t, std::size_t n) {
        us.push_back(t);
        total_us += t;
        frames += double(n);
    }
};
class Driver {
  public:
    explicit Driver(const Options& o)
        : o_(o), input_(o.inputs * o.callback), output_(o.outputs * o.callback) {
        for (auto& x : input_)
            x = random_value();
        for (std::size_t c = 0; c < o.inputs; ++c)
            in_.push_back(input_.data() + c * o.callback);
        for (std::size_t c = 0; c < o.outputs; ++c)
            out_.push_back(output_.data() + c * o.callback);
    }
    double call(convolver::HostProcessor& p) {
        const auto before = Clock::now();
        if (!p.process(std::span<const float* const>(in_), std::span<float* const>(out_),
                       o_.callback))
            throw std::runtime_error("processing refused");
        const auto t = microseconds(Clock::now() - before);
        checksum_ += output_[0];
        return t;
    }
    double checksum() const {
        return checksum_;
    }

  private:
    const Options& o_;
    std::vector<float> input_, output_;
    std::vector<const float*> in_;
    std::vector<float*> out_;
    double checksum_ = 0;
};
void report(const Options& o, std::size_t paths, Callbacks& c, double event_us, double prepare_ms,
            std::size_t repetitions, double checksum, double prepared_bytes = -1) {
    if (!std::isfinite(checksum))
        throw std::runtime_error("nonfinite benchmark output");
    std::sort(c.us.begin(), c.us.end());
    const auto percentile = [&](double q) {
        return c.us.empty() ? 0.0 : c.us[static_cast<std::size_t>(q * double(c.us.size() - 1))];
    };
    // New columns go at the end, so rows from older builds still line up.
    std::cout << "backend,kernels,scenario,block,callback,taps,channels,paths,repetitions,"
                 "ns_per_frame,p50_us,p99_us,p999_us,max_us,event_us,prepare_ms,filter,"
                 "thread_denormals,callbacks,layout,prepared_mib\n"
              << std::setprecision(6) << convolver::fft_backend_name() << ','
              << convolver::detail::kernels().name << ',' << o.scenario << ',' << o.block << ','
              << o.callback << ',' << o.taps << ',' << o.inputs << "->" << o.outputs << ',' << paths
              << ',' << repetitions << ',' << c.total_us * 1e3 / c.frames << ',' << percentile(.5)
              << ',' << percentile(.99) << ',' << percentile(.999) << ','
              << (c.us.empty() ? 0.0 : c.us.back()) << ',' << event_us << ',' << prepare_ms << ','
              << o.filter << ',' << o.thread_denormals << ',' << c.us.size() << ',' << o.layout
              << ',' << (prepared_bytes < 0 ? -1.0 : prepared_bytes / (1024.0 * 1024.0)) << '\n';
}
void write_crossover(const Options& o, const std::filesystem::path& dir) {
    std::filesystem::create_directories(dir);
    std::vector<float> samples(o.taps * o.outputs);
    for (auto& x : samples)
        x = random_value() * .02f;
    {
        convolver::AudioWriter writer(
            dir / "crossover.wav", convolver::AudioInfo{48000, o.outputs},
            convolver::OutputEncoding{convolver::Container::wav, convolver::SampleType::float32});
        writer.write(samples);
        writer.close();
    }
    std::ofstream cfg(dir / "filter.cfg");
    cfg << "48000 " << o.inputs << ' ' << o.outputs << " 0\n";
    for (std::size_t i = 0; i < o.inputs; ++i)
        cfg << (i ? " 0" : "0");
    cfg << '\n';
    for (std::size_t i = 0; i < o.outputs; ++i)
        cfg << (i ? " 0" : "0");
    cfg << '\n';
    for (std::size_t out = 0; out < o.outputs; ++out)
        cfg << "crossover.wav\n" << out << '\n' << out % o.inputs << '\n' << out << '\n';
}
} // namespace

int main(int argc, char** argv) {
    try {
        const auto o = parse(argc, argv);
        convolver::detail::set_denormals_flushed(o.thread_denormals == "flush");
        if (o.scenario == "load") {
            const auto dir = std::filesystem::temp_directory_path() /
                             ("convolver-load-benchmark-" + std::to_string(o.taps) + "-" +
                              std::to_string(o.inputs) + "-" + std::to_string(o.outputs));
            write_crossover(o, dir);
            Callbacks loads;
            std::size_t repetitions = 0, paths = 0;
            const auto start = Clock::now();
            do {
                const auto before = Clock::now();
                const auto config = convolver::load_configuration(dir / "filter.cfg");
                loads.add(microseconds(Clock::now() - before), o.taps * config.paths.size());
                paths = config.paths.size();
                ++repetitions;
            } while (std::chrono::duration<double>(Clock::now() - start).count() < o.seconds);
            std::filesystem::remove_all(dir);
            // ns_per_frame here is per decoded path tap; p50..max are whole loads.
            report(o, paths, loads, 0, 0, repetitions, 0);
            return 0;
        }
        if (o.scenario == "state") {
            convolver::HostState state;
            state.configuration = configuration(o, .02f);
            state.settings = convolver::HostSettings{};
            // Encoded where it fits, so the size is that of real bytes; the
            // command line alone plays a filter whose state is too large.
            const auto size = convolver::encoded_host_state_size(state);
            const bool fits = size <= convolver::max_host_state_bytes;
            std::cout << "state_bytes,fits\n"
                      << (fits ? convolver::encode_host_state(state).size() : size) << ',' << fits
                      << '\n';
            return 0;
        }
        // Built once, outside the timed preparation, as an adapter's
        // HostFilter shares its accepted filter.
        const auto config = playback(o, .02f);
        const auto paths =
            config.filter->paths.size() * (config.each_channel ? config.each_channel : 1);
        // Callbacks covering the whole filter and two blocks: long enough for
        // the history to fill after a costly moment.
        const auto span = (o.taps + 2 * o.block + o.callback - 1) / o.callback;
        Driver driver(o);
        Callbacks callbacks;
        double event_us = 0, prepare_ms = 0, prepared_bytes = -1;
        // The heap one processor holds once prepared, from the first one built.
        const auto measured = [&](double before) {
            if (prepared_bytes < 0 && before >= 0)
                prepared_bytes = heap_in_use() - before;
        };
        std::size_t repetitions = 0;
        auto start = Clock::now();
        const auto elapsed = [&] {
            return std::chrono::duration<double>(Clock::now() - start).count();
        };
        if (o.scenario == "startup") {
            do {
                const auto heap = heap_in_use();
                const auto before = Clock::now();
                convolver::HostProcessor p(config, o.callback, o.block);
                prepare_ms += microseconds(Clock::now() - before) / 1e3;
                measured(heap);
                for (std::size_t i = 0; i < span; ++i)
                    callbacks.add(driver.call(p), o.callback);
                ++repetitions;
            } while (elapsed() < o.seconds);
            prepare_ms /= double(repetitions);
        } else {
            const auto heap = heap_in_use();
            convolver::HostProcessor p(config, o.callback, o.block);
            measured(heap);
            for (std::size_t i = 0; i < span; ++i)
                driver.call(p);
            // The timed seconds start after preparation and warm-up, so a
            // slow preparation cannot leave only one batch of callbacks to
            // measure (jrp's Mac results on PERF-2).
            start = Clock::now();
            if (o.scenario == "warm") {
                do {
                    for (int i = 0; i < 64; ++i)
                        callbacks.add(driver.call(p), o.callback);
                    ++repetitions;
                } while (elapsed() < o.seconds);
            } else if (o.scenario == "reset" || o.scenario == "replace") {
                const auto replacement = playback(o, .01f);
                do {
                    const auto before = Clock::now();
                    if (o.scenario == "reset") {
                        p.reset();
                        event_us += microseconds(Clock::now() - before);
                    } else {
                        auto prepared = p.prepare(replacement);
                        prepare_ms += microseconds(Clock::now() - before) / 1e3;
                        p.publish(std::move(prepared));
                    }
                    for (std::size_t i = 0; i < span; ++i)
                        callbacks.add(driver.call(p), o.callback);
                    p.collect();
                    ++repetitions;
                } while (elapsed() < o.seconds);
                event_us /= double(repetitions);
                prepare_ms /= double(repetitions);
            } else {
                throw std::invalid_argument(usage);
            }
        }
        report(o, paths, callbacks, event_us, prepare_ms, repetitions, driver.checksum(),
               prepared_bytes);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
