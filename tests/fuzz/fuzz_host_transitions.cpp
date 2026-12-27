// SPDX-License-Identifier: GPL-2.0-or-later
// ROBUST-1: filter changes and the controls around them, in any order,
// through the layer every plug-in format shares. The input is a sequence of
// operations, one byte choosing each and the bytes after it its values:
// loads of filters built from the bytes (direct and FFT lengths, routes,
// gains and delays, nonfinite taps among them) published while audio plays,
// restores of the filter that plays, callbacks of every size up to the block
// with any input (nonfinite and out-of-range samples included), resets,
// bypass, Gain, Mix and Gain mode, mutes and collections, as adapters make
// them. Checks: process() accepts every callback the processor was built
// for, every output sample is finite, and from a reset (or the start) until
// input other than zero arrives the output is exactly silent, whatever was
// published meanwhile. A load may be refused; nothing may throw from the
// audio side. Single-threaded: the threads' contract is
// native.playing_processor's and the adapters' tests'.
#include "convolver/host.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

namespace {
using namespace convolver;

// The input's bytes in order, then zeros.
class Bytes {
  public:
    Bytes(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
    std::uint8_t next() noexcept {
        return at_ < size_ ? data_[at_++] : 0;
    }
    bool done() const noexcept {
        return at_ >= size_;
    }

  private:
    const std::uint8_t* data_;
    std::size_t size_, at_ = 0;
};

// A sample or tap: mostly ordinary values, sometimes the edges of float.
float value(Bytes& b) {
    const auto v = b.next();
    switch (v) {
    case 250:
        return std::numeric_limits<float>::quiet_NaN();
    case 251:
        return std::numeric_limits<float>::infinity();
    case 252:
        return -std::numeric_limits<float>::max();
    case 253:
        return std::numeric_limits<float>::denorm_min();
    case 254:
        return 1e30f;
    case 255:
        return -0.f;
    default:
        return (static_cast<float>(v) - 125.f) / 64.f;
    }
}

// Filter lengths either side of the direct sum's reach and the first FFT
// stages, and a long one.
constexpr std::size_t lengths[] = {1, 2, 63, 64, 65, 257, 1500, 9000};

Configuration filter(Bytes& b, std::size_t inputs, std::size_t outputs) {
    Configuration c;
    c.sample_rate = 48000;
    c.input_channels = inputs;
    c.output_channels = outputs;
    if (b.next() & 1) {
        c.input_delays.resize(inputs);
        for (auto& d : c.input_delays)
            d = b.next() % 40;
        c.output_delays.resize(outputs);
        for (auto& d : c.output_delays)
            d = b.next() % 40;
    }
    const std::size_t paths = 1 + b.next() % 4;
    for (std::size_t k = 0; k < paths; ++k) {
        FilterPath p;
        const auto length = lengths[b.next() % std::size(lengths)];
        p.impulse.resize(length);
        // A few taps from the input, the rest a decaying pattern, so long
        // filters stay cheap to describe.
        const std::size_t given = std::min<std::size_t>(length, 1 + b.next() % 8);
        for (std::size_t t = 0; t < given; ++t)
            p.impulse[t * (length / given)] = value(b);
        for (std::size_t t = 0; t < length; t += 97)
            p.impulse[t] += 0.01f / static_cast<float>(1 + t);
        const float gains[] = {1.f, 0.5f, -1.f, 0.f, -0.f, 0.25f, 2.f, 1e-6f};
        p.inputs.push_back({b.next() % inputs, gains[b.next() % std::size(gains)]});
        if (b.next() & 1)
            p.inputs.push_back({b.next() % inputs, gains[b.next() % std::size(gains)]});
        p.outputs.push_back({b.next() % outputs, gains[b.next() % std::size(gains)]});
        c.paths.push_back(std::move(p));
    }
    return c;
}

void check(bool ok) {
    if (!ok)
        std::abort();
}
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    Bytes b(data, size);
    const std::size_t inputs = 1 + b.next() % 2, outputs = 1 + b.next() % 2;
    constexpr std::size_t blocks[] = {1, 17, 64, 256, 512};
    const std::size_t block = blocks[b.next() % std::size(blocks)];
    HostSettings settings;
    settings.latency = host_latencies[b.next() % host_latencies.size()];
    const HostLayout host{48000, inputs, outputs};

    HostFilter accepted(8);
    std::optional<HostProcessor> processor;
    std::optional<HostState> last; // The state loaded last, to restore again.
    // An empty instance plays its input, as an adapter starts one.
    processor.emplace(unfiltered_playback(host, false, true), block, settings);
    const auto install = [&](const HostPlayback& p) {
        if (!processor->keep(p))
            processor->replace(p);
    };
    const auto load = [&](HostState state) {
        try {
            auto copy = state;
            accepted.load(std::move(state), host, install, {}, &*processor);
            last = std::move(copy);
        } catch (const std::exception&) {
            // Refused: the filter that played plays on.
        }
    };

    std::vector<float> in_data(inputs * block), out_data(outputs * block);
    std::vector<const float*> in(inputs);
    std::vector<float*> out(outputs);
    for (std::size_t c = 0; c < inputs; ++c)
        in[c] = in_data.data() + c * block;
    for (std::size_t c = 0; c < outputs; ++c)
        out[c] = out_data.data() + c * block;
    bool silent = true; // Nothing but zeros heard since the start or a reset.
    std::size_t frames = 0;
    constexpr std::size_t most_frames = 96000, most_operations = 96;
    for (std::size_t op = 0; op < most_operations && !b.done() && frames < most_frames; ++op) {
        const auto choice = b.next();
        switch (choice % 9) {
        case 0: // A new filter, published while audio plays.
            load(HostState{filter(b, inputs, outputs)});
            break;
        case 1: { // A callback.
            const std::size_t n = 1 + b.next() % block;
            const bool quiet = b.next() % 4 == 0;
            for (std::size_t c = 0; c < inputs; ++c)
                for (std::size_t t = 0; t < n; ++t) {
                    const float x = quiet ? 0.f : value(b);
                    in_data[c * block + t] = x;
                    silent = silent && x == 0.f;
                }
            check(processor->process(in, out, n));
            for (std::size_t c = 0; c < outputs; ++c)
                for (std::size_t t = 0; t < n; ++t) {
                    check(std::isfinite(out[c][t]));
                    check(!silent || out[c][t] == 0.f);
                }
            frames += n;
            break;
        }
        case 2:
            processor->reset();
            silent = true;
            break;
        case 3:
            processor->set_bypass(b.next() & 1);
            break;
        case 4: {
            const auto v = b.next();
            processor->set_gain_db(min_gain_db + (max_gain_db - min_gain_db) * v / 255.0);
            processor->set_mix(b.next() / 255.0);
            processor->set_gain_mode(static_cast<GainMode>(b.next() % gain_mode_count));
            break;
        }
        case 5:
            if (b.next() & 1)
                processor->mute();
            else
                processor->silence(processor->publications());
            break;
        case 6:
            processor->collect();
            // EDGE-20: each output's settings too, from the same byte so that
            // the seeds read as before.
            if (choice >= 128) {
                std::vector<HostOutputPlay> plays(outputs);
                for (std::size_t c = 0; c < outputs; ++c)
                    plays[c] = {(choice - 191) / 64.0, c % 2 ? choice * std::size_t{9} : 0};
                const auto after = processor->publications() + (choice >> 1 & 1);
                processor->set_outputs(plays, after);
                processor->set_never_unfiltered(choice & 1, after);
            }
            break;
        case 7: // The host restores the state that plays (PLUG-38).
            if (last)
                load(*last);
            break;
        case 8: // Back to no filter.
            load(HostState{});
            break;
        }
    }
    return 0;
}
