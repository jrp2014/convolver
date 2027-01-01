// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4. What a bank of filters costs to open, and what the host's switch to
// one that does not run adds to a callback: the limit of host switching
// (max_switched_bytes) and the budget of an idle filter that catches up rest on
// these figures (docs/archive/reviews/2026-12-28-banks-of-filters.md and
// 2027-01-01-catching-up.md).
#include "convolver/host.hpp"
#include "host_instance.hpp"
#include "noise_fixture.hpp"
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace convolver;
using Clock = std::chrono::steady_clock;
struct Bank {
    Workload filter;
    unsigned count;
};
constexpr Bank banks[] = {
    {{"room", 2, 2, 65536, false}, 8},         {{"crossover", 2, 6, 65536, false}, 8},
    {{"surround", 8, 8, 65536, false}, 8},     {{"wide", 16, 16, 65536, false}, 8},
    {{"matrix", 8, 8, 65536, true}, 3},        {{"stereo10", 2, 2, 10 * rate, false}, 3},
    {{"stereo10", 2, 2, 10 * rate, false}, 8}, {{"stereo30", 2, 2, 30 * rate, false}, 2},
    {{"stereo30", 2, 2, 30 * rate, false}, 5},
};
double ms(Clock::duration d) {
    return std::chrono::duration<double, std::milli>(d).count();
}
HostState state_of(const Bank& b) {
    HostBank bank;
    bank.playing = 0;
    bank.partner = 1;
    bank.match_levels = bank.delays_known = true;
    for (unsigned i = 0; i < b.count; ++i) {
        HostSlot s;
        s.letter = i;
        s.filter = std::make_shared<const Configuration>(fixture(b.filter, {42 + 59 * i}));
        bank.slots.push_back(std::move(s));
    }
    HostState state;
    state.bank = std::make_shared<const HostBank>(std::move(bank));
    return state;
}
// How long a project holds the host: as Convolver saved it, with the loudness
// of each filter, and as another program or an earlier step made it, without.
void open() {
    std::cout << "bank,filters,frames,prepared_mib,round,saved_ms,unmeasured_ms\n";
    for (const auto& b : banks) {
        const HostLayout host{rate, b.filter.inputs, b.filter.outputs};
        const auto unmeasured = state_of(b);
        HostState saved;
        for (unsigned round = 0; round < 6; ++round) {
            double times[2]{};
            HostSwitching sizes;
            for (const bool measured : {false, true}) {
                HostInstance instance(16, "benchmark");
                if (!instance.start(host, 512, {}, false))
                    throw std::runtime_error("the instance did not start");
                HostRequest request;
                request.kind = HostRequestKind::session;
                auto state = measured && saved.bank ? saved : unmeasured;
                const auto from = Clock::now();
                (void)instance.install(std::move(state), request, host);
                times[measured] = ms(Clock::now() - from);
                sizes = instance.filter.host_switching(host);
                saved = decode_host_state(encode_host_state(instance.filter.snapshot().view()));
            }
            if (round) // The first has the caches to fill, and nothing saved.
                std::cout << b.filter.name << ',' << b.count << ',' << b.count * b.filter.taps
                          << ',' << (sizes.prepared_bytes >> 20) << ',' << round << ',' << times[1]
                          << ',' << times[0] << std::endl;
        }
    }
}
// The callbacks of a pair playing, of the call that switches to a filter that
// does not run (which forgets what it heard before), of its warm-up and of the
// crossfade, in microseconds.
void switches() {
    std::cout << "bank,filters,callback,phase,calls,median_us,p99_us,max_us,period_us\n";
    for (const auto& b : banks) {
        if (b.count < 3)
            continue;
        const HostLayout host{rate, b.filter.inputs, b.filter.outputs};
        HostFilter filter(16);
        std::unique_ptr<HostProcessor> processor;
        HostRequest request;
        request.kind = HostRequestKind::session;
        for (const unsigned callback : {32u, 64u, 256u}) {
            filter.load(
                state_of(b), host,
                [&](const HostPlayback& p) {
                    processor = std::make_unique<HostProcessor>(p, callback);
                },
                request);
            constexpr unsigned frames = 1U << 16;
            std::vector<float> input(std::size_t{frames} * b.filter.inputs),
                output(std::size_t{callback} * b.filter.outputs);
            std::ranges::generate(input, Noise{7});
            std::vector<const float*> in(b.filter.inputs);
            std::vector<float*> out(b.filter.outputs);
            for (std::size_t o = 0; o < out.size(); ++o)
                out[o] = output.data() + o * callback;
            unsigned at = 0;
            const auto play = [&] {
                for (std::size_t i = 0; i < in.size(); ++i)
                    in[i] = input.data() + i * frames + at;
                at = (at + callback) % frames;
                const auto from = Clock::now();
                if (!processor->process(in, out, callback))
                    throw std::runtime_error("the bank refused audio");
                return 1000 * ms(Clock::now() - from);
            };
            for (unsigned t = 0; t < b.filter.taps + frames; t += callback)
                play();
            enum { steady, first, warming, fading };
            std::vector<double> times[4];
            for (unsigned k = 0; k < 24; ++k) {
                for (unsigned i = 0; i < 400; ++i)
                    times[steady].push_back(play());
                // In turn, so that the next is always one that does not run.
                if (!processor->select(b.count - 1 - k % b.count))
                    throw std::runtime_error("a slot was refused");
                times[first].push_back(play());
                while (processor->waiting_frames())
                    times[warming].push_back(play());
                for (unsigned i = 0; i < 256; i += callback)
                    times[fading].push_back(play());
            }
            constexpr const char* names[] = {"steady", "first", "warming", "fading"};
            for (const auto phase : {steady, first, warming, fading}) {
                auto& t = times[phase];
                if (t.empty())
                    continue;
                std::ranges::sort(t);
                std::cout << b.filter.name << ',' << b.count << ',' << callback << ','
                          << names[phase] << ',' << t.size() << ',' << t[t.size() / 2] << ','
                          << t[t.size() * 99 / 100] << ',' << t.back() << ','
                          << 1e6 * callback / rate << std::endl;
            }
        }
    }
}
} // namespace
int main(int argc, char** argv) {
    const std::string_view what = argc == 2 ? argv[1] : "";
    if (what == "--open") {
        open();
    } else if (what == "--switch") {
        switches();
    } else {
        std::cerr << "usage: convolver_banks_benchmark --open | --switch\n";
        return 1;
    }
}
