// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-69: the bare scheduler probe. Plays empty audio callbacks at the
// load-timing harness's pace for each way its audio thread can wait, with no
// plug-in and nothing loading, and prints how late the thread woke. If the
// thread wakes late here, the machine (or its scheduling of this kind of
// thread) cannot qualify load timings, whatever the plug-in does
// (docs/develop/load-timing.md#the-audio-threads-scheduling).
//
// It needs only this file, audio_thread.hpp and audio_thread.cpp beside it:
//   c++ -std=c++20 -O2 scheduler_probe.cpp audio_thread.cpp -o scheduler_probe
//   ./scheduler_probe --seconds 10
#include "audio_thread.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#if !defined(_WIN32)
#include <sys/utsname.h>
#endif

namespace {
namespace at = convolver::plugin_test::audio_thread;

int usage() {
    std::cerr
        << "usage: scheduler_probe [--seconds S] [--block FRAMES] [--rate HZ] [--json FILE]\n"
           "  plays empty callbacks of FRAMES frames at HZ (512 at 48000, as the load-timing\n"
           "  tests do) for S seconds (10) for each way of waiting, and prints how late the\n"
           "  thread woke; --json also writes every wake\n";
    return 2;
}

std::string system_name() {
#if defined(_WIN32)
    return "Windows";
#else
    utsname u{};
    if (uname(&u) != 0)
        return "unknown";
    return std::string(u.sysname) + " " + u.release + " " + u.machine;
#endif
}
} // namespace

int main(int argc, char** argv) {
    double seconds = 10, rate = 48000;
    long block = 512;
    std::string json;
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        if (i + 1 >= argc)
            return usage();
        const char* value = argv[++i];
        char* end = nullptr;
        if (flag == "--seconds")
            seconds = std::strtod(value, &end);
        else if (flag == "--rate")
            rate = std::strtod(value, &end);
        else if (flag == "--block")
            block = std::strtol(value, &end, 10);
        else if (flag == "--json") {
            json = value;
            continue;
        } else
            return usage();
        if (end == value || *end != '\0')
            return usage();
    }
    if (!(seconds > 0) || !(rate > 0) || block <= 0)
        return usage();
    const at::Seconds period(static_cast<double>(block) / rate);
    std::printf("Bare scheduler probe (PERF-69): %s, %u processors\n"
                "%ld-frame callbacks at %.0f Hz (a %.2f ms period), %.0f s for each way of "
                "waiting; late: woke after the next callback was due\n",
                system_name().c_str(), std::thread::hardware_concurrency(), block, rate,
                period.count() * 1000, seconds);
    std::vector<at::Probe> probes;
    for (const auto s : at::available()) {
        probes.push_back(at::probe(s, period, at::Seconds(seconds)));
        std::fflush(stdout);
    }
    std::cout << at::probe_table(probes);
    if (!json.empty()) {
        std::ofstream out(json);
        out << "{\"system\": \"" << system_name() << "\", \"period\": " << period.count()
            << ", \"probes\": [";
        for (std::size_t i = 0; i < probes.size(); ++i) {
            const auto& p = probes[i];
            out << (i ? ",\n  " : "\n  ") << "{\"waiting\": \"" << at::name(p.wanted)
                << "\", \"late\": " << p.late << ", \"wakes\": [";
            for (std::size_t k = 0; k < p.wakes.size(); ++k)
                out << (k ? ", " : "") << p.wakes[k];
            out << "]}";
        }
        out << "\n]}\n";
        if (!out) {
            std::cerr << "could not write " << json << '\n';
            return 1;
        }
        std::cout << "wakes: " << json << '\n';
    }
    return 0;
}
