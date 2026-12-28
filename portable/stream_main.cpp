// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-21: convolver-stream, PCM from standard input to standard output through
// the shared stream processor, controlled over a local socket.
#include "cli_entry.hpp"
#include "stream_channel.hpp"
#include "stream_control.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
using namespace convolver;
int positive(std::string_view arg) {
    int value = 0;
    auto end = arg.data() + arg.size();
    auto result = std::from_chars(arg.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || value <= 0)
        throw std::invalid_argument("Expected a positive integer");
    return value;
}
void serve(StreamChannel& channel, StreamControl& control) {
    std::array<char, 1024> buffer{};
    std::string line;
    while (const auto n = channel.read(buffer))
        for (char ch : std::string_view(buffer.data(), n)) {
            if (ch == '\n') {
                if (line.ends_with('\r'))
                    line.pop_back();
                if (!channel.write(control.request(line) + "\n"))
                    return;
                line.clear();
            } else if (line.size() < max_control_request + 2)
                line.push_back(ch);
        }
}
void pump(HostProcessor& processor, StreamControl& control, HostLayout layout, std::size_t frames) {
    std::vector<float> pcm(frames * std::max(layout.inputs, layout.outputs));
    std::vector<float> in(frames * layout.inputs), out(frames * layout.outputs);
    std::vector<const float*> sources(layout.inputs);
    std::vector<float*> targets(layout.outputs);
    for (std::size_t c = 0; c < layout.inputs; ++c)
        sources[c] = in.data() + c * frames;
    for (std::size_t c = 0; c < layout.outputs; ++c)
        targets[c] = out.data() + c * frames;
    const auto stride = layout.inputs * sizeof(float);
    std::size_t partial = 0;
    for (;;) {
        std::cin.read(reinterpret_cast<char*>(pcm.data()),
                      static_cast<std::streamsize>(frames * stride));
        auto bytes = static_cast<std::size_t>(std::cin.gcount());
        if (std::cin.bad() || (std::cin.fail() && !std::cin.eof()))
            throw std::runtime_error("Reading the input PCM failed");
        // Only the last read can be short. Its complete frames still play
        // before a partial frame at the end is reported.
        // native_run() took counts of 1 or more: NOLINTNEXTLINE(clang-analyzer-core.DivideZero)
        const auto count = bytes / stride;
        partial = bytes % stride;
        if (!count) {
            if (partial)
                break;
            return;
        }
        for (std::size_t i = 0; i < count; ++i)
            for (std::size_t c = 0; c < layout.inputs; ++c)
                in[c * frames + i] = pcm[i * layout.inputs + c];
        control.begin_block();
        if (!processor.process(sources, targets, count))
            throw std::runtime_error("Processing failed");
        control.end_block();
        for (std::size_t i = 0; i < count; ++i)
            for (std::size_t c = 0; c < layout.outputs; ++c)
                pcm[i * layout.outputs + c] = targets[c][i];
        std::cout
            .write(reinterpret_cast<const char*>(pcm.data()),
                   static_cast<std::streamsize>(count * layout.outputs * sizeof(float)))
            .flush();
        if (!std::cout)
            throw std::runtime_error("Output write failed");
        if (partial)
            break;
    }
    throw std::runtime_error("The input ended part way through a frame: its last " +
                             std::to_string(partial) + " bytes were not played");
}
} // namespace

int convolver::cli::native_run(int argc, std::filesystem::path::value_type** argv) try {
    std::vector<std::string> args;
    for (int i = 1; i < std::min(argc, 6); ++i)
        args.push_back(detail::utf8_string(argv[i]));
    if (argc < 7 || args[0] != "--control-fd")
        throw std::invalid_argument(
            "Usage: convolver-stream --control-fd FD RATE INPUTS OUTPUTS FILTER [FILTER ...]");
    if constexpr (std::endian::native != std::endian::little)
        throw std::runtime_error("This stream transport requires little-endian float PCM");
    if (!prepare_pcm_streams())
        throw std::invalid_argument("Redirect both PCM streams before starting the player");
    StreamChannel channel(positive(args[1]));
    HostLayout layout{positive(args[2]), static_cast<std::size_t>(positive(args[3])),
                      static_cast<std::size_t>(positive(args[4]))};
    if (layout.sample_rate > max_sample_rate || layout.inputs > max_channel_count ||
        layout.outputs > max_channel_count)
        throw std::invalid_argument("Stream layout out of range");
    std::vector<std::filesystem::path> files(argv + 6, argv + argc);
    const auto first = stream_playback(files.front(), layout);
    // At zero latency, finish a replacement's entire fade in one full
    // block so a second group's settings cannot overtake its filter.
    const auto frames = std::max<std::size_t>(
        256, (static_cast<std::size_t>(layout.sample_rate) * 256 + 47999) / 48000);
    HostProcessor processor(first, frames);
    StreamControl control(processor, layout, std::move(files), first);
    std::thread worker([&] {
        try {
            serve(channel, control);
        } catch (const std::exception& error) {
            std::cerr << "Control stopped: " << error.what() << '\n';
        }
        // Whatever ended the control thread, the controller sees the channel
        // close rather than waiting for a reply that will never come.
        channel.close();
    });
    // The channel closes at once even when the control thread is busy
    // elsewhere, such as in a load waiting on file I/O, which the stop cannot
    // interrupt: the player then exits once the load returns.
    const auto finish = [&] {
        channel.stop();
        worker.join();
    };
    try {
        pump(processor, control, layout, frames);
    } catch (...) {
        finish();
        throw;
    }
    finish();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
