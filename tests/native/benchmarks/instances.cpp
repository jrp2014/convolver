// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-55: many plug-in instances on one host thread. Each callback runs N
// HostProcessors in series, as a host's audio thread runs the plug-ins of a
// session, once every period of real time (or as fast as it can with
// --flat-out), and reports each callback's time for all N: its percentiles,
// the longest, and how many overran the period. All N are built together and
// live together, as a host's are, so each takes its own stagger
// (detail::EngineAccess::stagger_schedule); a build from before PERF-55 shows them aligned.
#include "convolver/engine.hpp"
#include "convolver/host.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
struct Options {
    std::size_t taps = 65536, channels = 2, callback = 64, instances = 8, latency = 0;
    double seconds = 4;
    std::string filter = "noise";
    bool realtime = true;
};
const char* usage = "usage: convolver_instances_benchmark [--taps N] [--channels N] [--callback "
                    "FRAMES] [--instances N] [--latency FRAMES] [--seconds S] [--filter "
                    "noise|decaying] [--flat-out]\n"
                    "A stereo filter (one path per channel) of noise, or of noise fading at 35 dB "
                    "a second, at 48 kHz.";
Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string key = argv[i];
        if (key == "--flat-out") {
            o.realtime = false;
            continue;
        }
        if (i + 1 >= argc)
            throw std::invalid_argument(usage);
        const std::string value = argv[++i];
        if (key == "--taps")
            o.taps = std::stoul(value);
        else if (key == "--channels")
            o.channels = std::stoul(value);
        else if (key == "--callback")
            o.callback = std::stoul(value);
        else if (key == "--instances")
            o.instances = std::stoul(value);
        else if (key == "--latency")
            o.latency = std::stoul(value);
        else if (key == "--seconds")
            o.seconds = std::stod(value);
        else if (key == "--filter")
            o.filter = value;
        else
            throw std::invalid_argument(usage);
    }
    if (!o.taps || !o.channels || !o.callback || !o.instances || !std::isfinite(o.seconds) ||
        o.seconds <= 0 || o.seconds > 600 || (o.filter != "noise" && o.filter != "decaying"))
        throw std::invalid_argument(usage);
    return o;
}
std::uint32_t state = 12345;
float random_value() {
    state = 1664525 * state + 1013904223;
    return float(state >> 8) / 16777216.f - .5f;
}
convolver::Configuration configuration(const Options& o) {
    convolver::Configuration c{48000, o.channels, o.channels, 0, {}, {}, {}};
    const double decay = o.filter == "decaying" ? -1 / (0.25 * 48000) : 0;
    for (std::size_t channel = 0; channel < o.channels; ++channel) {
        convolver::FilterPath p;
        p.inputs = {{channel, 1}};
        p.outputs = {{channel, 1}};
        p.impulse.resize(o.taps);
        for (std::size_t t = 0; t < o.taps; ++t)
            p.impulse[t] = static_cast<float>(random_value() * .02 * std::exp(decay * double(t)));
        c.paths.push_back(std::move(p));
    }
    return c;
}
} // namespace

int main(int argc, char** argv) {
    try {
        const auto o = parse(argc, argv);
        const auto playback = convolver::filter_playback(configuration(o));
        std::vector<std::unique_ptr<convolver::HostProcessor>> processors;
        const auto built = Clock::now();
        for (std::size_t i = 0; i < o.instances; ++i)
            processors.push_back(std::make_unique<convolver::HostProcessor>(
                playback, o.callback, convolver::HostProcessor::AnyLatency(o.latency)));
        const double prepare_ms =
            std::chrono::duration<double, std::milli>(Clock::now() - built).count() /
            double(o.instances);
        std::vector<float> input(o.channels * o.callback), output(input.size());
        for (auto& x : input)
            x = random_value() * .5f;
        std::vector<const float*> in(o.channels);
        std::vector<float*> out(o.channels);
        for (std::size_t c = 0; c < o.channels; ++c) {
            in[c] = input.data() + c * o.callback;
            out[c] = output.data() + c * o.callback;
        }
        const auto run = [&] {
            for (auto& p : processors)
                if (!p->process(in, out, o.callback))
                    throw std::runtime_error("processing refused");
        };
        // Past the filter and the largest block, so every history is full.
        for (std::size_t i = 0; i < (o.taps + 32768) / o.callback + 1; ++i)
            run();
        const double period_us = 1e6 * double(o.callback) / 48000.0;
        const auto period = std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double, std::micro>(period_us));
        std::vector<double> us;
        std::size_t late = 0;
        double busy_us = 0;
        const auto start = Clock::now();
        auto due = start + period;
        do {
            if (o.realtime) {
                // Sleep, then spin, to the start of this period.
                while (Clock::now() < due - period - std::chrono::microseconds(100))
                    std::this_thread::sleep_for(std::chrono::microseconds(50));
                while (Clock::now() < due - period) {
                }
            }
            const auto before = Clock::now();
            run();
            const auto after = Clock::now();
            const double t = std::chrono::duration<double, std::micro>(after - before).count();
            us.push_back(t);
            busy_us += t;
            if (o.realtime) {
                if (after > due) {
                    ++late;
                    due = after; // Start again from here.
                }
                due += period;
            }
        } while (std::chrono::duration<double>(Clock::now() - start).count() < o.seconds);
        std::sort(us.begin(), us.end());
        const auto percentile = [&](double q) {
            return us[static_cast<std::size_t>(q * double(us.size() - 1))];
        };
        const double per_frame =
            busy_us * 1e3 / (double(us.size()) * double(o.callback) * double(o.instances));
        std::cout << "backend,taps,channels,callback,latency,instances,filter,realtime,"
                     "ns_per_frame_instance,p50_us,p99_us,p999_us,max_us,period_us,late,"
                     "callbacks,prepare_ms_per_instance\n"
                  << std::setprecision(6) << convolver::fft_backend_name() << ',' << o.taps << ','
                  << o.channels << ',' << o.callback << ',' << o.latency << ',' << o.instances
                  << ',' << o.filter << ',' << (o.realtime ? 1 : 0) << ',' << per_frame << ','
                  << percentile(.5) << ',' << percentile(.99) << ',' << percentile(.999) << ','
                  << us.back() << ',' << period_us << ',' << late << ',' << us.size() << ','
                  << prepare_ms << '\n';
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
