// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-79. One engine and workload per Linux process so RSS and FFTW planning
// history belong to just that run. See run_zita.sh and fft-measurements.md.
#include "convolver/engine.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sched.h>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/resource.h>
#include <thread>
#include <vector>
#include <zita-convolver.h>

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
constexpr unsigned rate = 48000;
struct Workload {
    std::string_view name;
    unsigned inputs, outputs, taps;
    bool dense;
};
constexpr Workload cases[] = {
    {"short", 2, 2, 2048, false},         {"room", 2, 2, 65536, false},
    {"crossover", 2, 6, 65536, false},    {"matrix", 8, 8, 65536, true},
    {"reverb10", 2, 2, 10 * rate, false}, {"reverb30", 2, 2, 30 * rate, false},
    {"reverb60", 2, 2, 60 * rate, false}, {"true30", 2, 2, 30 * rate, true},
};

struct Noise {
    std::uint32_t state;
    float next() {
        state = state * 1664525U + 1013904223U;
        return static_cast<float>(state >> 8) / 16777216.0F - 0.5F;
    }
};

convolver::Configuration fixture(const Workload& w) {
    convolver::Configuration c{rate, w.inputs, w.outputs, 0, {}, {}, {}};
    Noise noise{42};
    for (unsigned o = 0; o < w.outputs; ++o) {
        for (unsigned i = 0; i < w.inputs; ++i) {
            if (!w.dense && i != o % w.inputs)
                continue;
            auto& p = c.paths.emplace_back();
            p.inputs = {{i, 1}};
            p.outputs = {{o, 1}};
            p.impulse.resize(w.taps);
            for (unsigned t = 0; t < w.taps; ++t) {
                const double envelope = w.taps > 65536 ? std::exp(-6.0 * t / w.taps) : 1;
                p.impulse[t] = static_cast<float>(noise.next() * envelope * 0.001);
            }
        }
    }
    return c;
}

void check(int status) {
    if (status != 0)
        throw std::runtime_error("Zita returned " + std::to_string(status));
}

class Zita {
    Convproc conv;
    unsigned inputs, outputs;

  public:
    Zita(convolver::Configuration& c, unsigned block)
        : inputs(static_cast<unsigned>(c.input_channels)),
          outputs(static_cast<unsigned>(c.output_channels)) {
        const auto taps = c.paths.front().impulse.size();
        if (zita_convolver_major_version() != 4)
            throw std::runtime_error("requires zita-convolver 4");
        conv.set_options(0);
        check(conv.configure(
            inputs, outputs, static_cast<std::uint32_t>(taps), block, block, Convproc::MAXPART,
            static_cast<float>(c.paths.size()) / static_cast<float>(inputs * outputs)));
        for (auto& p : c.paths)
            check(conv.impdata_create(static_cast<unsigned>(p.inputs.front().channel),
                                      static_cast<unsigned>(p.outputs.front().channel), 1,
                                      p.impulse.data(), 0, static_cast<std::int32_t>(taps)));
        check(conv.start_process(0, SCHED_OTHER));
    }
    ~Zita() {
        conv.stop_process();
        while (!conv.check_stop())
            std::this_thread::sleep_for(1ms);
    }
    // Both engines accept and deliver interleaved buffers here.
    void process(std::span<const float> in, std::span<float> out, unsigned block) {
        for (unsigned i = 0; i < inputs; ++i) {
            auto* dst = conv.inpdata(i);
            for (unsigned t = 0; t < block; ++t)
                dst[t] = in[t * inputs + i];
        }
        check(conv.process(true));
        for (unsigned o = 0; o < outputs; ++o) {
            const auto* src = conv.outdata(o);
            for (unsigned t = 0; t < block; ++t)
                out[t * outputs + o] = src[t];
        }
    }
};

double cpu_seconds() {
    timespec t{};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t) != 0)
        throw std::runtime_error("cannot read process CPU clock");
    return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) * 1e-9;
}

// One differently weighted impulse per input, then silence. Check every
// output sample through the end of the IR and one further silent block.
double verify(auto& engine, const convolver::Configuration& c, unsigned block) {
    const auto taps = c.paths.front().impulse.size();
    std::vector<float> in(block * c.input_channels), out(block * c.output_channels);
    std::vector<double> expected(out.size());
    for (unsigned i = 0; i < c.input_channels; ++i)
        in[i] = static_cast<float>(i + 1) * 0.125F;
    double error = 0, peak = 0;
    for (std::size_t pos = 0; pos < taps + block; pos += block) {
        engine.process(in, out, block);
        std::ranges::fill(expected, 0);
        for (const auto& p : c.paths) {
            const double gain = static_cast<double>(p.inputs.front().channel + 1) * 0.125;
            for (unsigned t = 0; t < block && pos + t < taps; ++t)
                expected[t * c.output_channels + p.outputs.front().channel] +=
                    gain * p.impulse[pos + t];
        }
        for (std::size_t j = 0; j < out.size(); ++j) {
            if (!std::isfinite(out[j]))
                throw std::runtime_error("non-finite impulse response");
            peak = std::max(peak, std::abs(expected[j]));
            error = std::max(error, std::abs(expected[j] - out[j]));
        }
        std::ranges::fill(in, 0);
    }
    if (peak == 0 || error > peak * 1e-5)
        throw std::runtime_error("impulse response mismatch, relative error " +
                                 std::to_string(error / peak));
    return error / peak;
}

template <class Engine>
void measure(const Workload& w, unsigned block, std::string_view engine_name) {
    auto c = fixture(w);
    const auto start = Clock::now();
    Engine engine(c, block);
    const double prep = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    // Zita starts detached workers without a readiness barrier. Give them
    // time to enter their wait loops before the first impulse in either run.
    std::this_thread::sleep_for(50ms);
    const auto error = verify(engine, c, block);
    constexpr unsigned paced = 49152, offline = 524288;
    std::vector<float> input(paced * w.inputs), out(block * w.outputs);
    Noise noise{314159};
    for (auto& x : input)
        x = noise.next();
    auto process = [&](unsigned pos) {
        engine.process(
            std::span<const float>(input).subspan((pos % paced) * w.inputs, block * w.inputs), out,
            block);
    };
    for (unsigned pos = 0; pos < w.taps + paced; pos += block)
        process(pos);
    std::vector<double> times(paced / block);
    const auto period = std::chrono::duration<double>(double(block) / rate);
    unsigned over = 0, late = 0;
    const double cpu = cpu_seconds();
    const auto epoch = Clock::now();
    for (unsigned pos = 0; pos < paced; pos += block) {
        const auto due = epoch + std::chrono::duration_cast<Clock::duration>(
                                     std::chrono::duration<double>(double(pos) / rate));
        std::this_thread::sleep_until(due);
        const auto before = Clock::now();
        process(pos);
        const auto end = Clock::now();
        times[pos / block] = std::chrono::duration<double, std::micro>(end - before).count();
        over += end - before > period;
        late += end > due + period;
    }
    const double paced_cpu = cpu_seconds() - cpu;
    const double offline_start = cpu_seconds();
    const auto begin = Clock::now();
    for (unsigned pos = 0; pos < offline; pos += block)
        process(pos);
    const double wall = std::chrono::duration<double>(Clock::now() - begin).count();
    const double offline_cpu = cpu_seconds() - offline_start;
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0)
        throw std::runtime_error("cannot read process usage");
    std::ranges::sort(times);
    std::cout << std::setprecision(9) << w.name << ',' << w.inputs << ',' << w.outputs << ','
              << c.paths.size() << ',' << w.taps << ',' << block << ',' << engine_name << ','
              << error << ',' << prep << ',' << usage.ru_maxrss << ',' << times.size() << ','
              << times[(times.size() - 1) / 2] << ',' << times[(99 * times.size() - 1) / 100] << ','
              << times.back() << ',' << over << ',' << late << ',' << 100 * paced_cpu * rate / paced
              << ',' << 100 * offline_cpu * rate / offline << ',' << offline / (wall * rate)
              << '\n';
}

// The second Engine argument is latency, not the callback size.
struct Core : convolver::Engine {
    Core(const convolver::Configuration& c, unsigned) : Engine(c, 0) {}
};
} // namespace

int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--cases") {
        for (const auto& w : cases)
            std::cout << w.name << '\n';
        return 0;
    }
    if (argc == 4) {
        const std::string_view size = argv[3], name = argv[1];
        for (const auto& w : cases) {
            if (w.name != argv[2] || (size != "64" && size != "256"))
                continue;
            const auto block = size == "64" ? 64U : 256U;
            if (name == "core") {
                measure<Core>(w, block, convolver::fft_backend_name());
                return 0;
            }
            if (name == "zita") {
                measure<Zita>(w, block, "Zita");
                return 0;
            }
        }
    }
    throw std::invalid_argument("usage: convolver_zita_benchmark --cases | core|zita CASE 64|256");
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
