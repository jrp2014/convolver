// SPDX-License-Identifier: GPL-2.0-or-later
// POSIX transport for the in-tree stream processor.
#include "convolver/io.hpp"
#include "stream_control.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstring>
#include <iostream>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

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
// ROBUST-26: the control thread waits in poll() for the socket and for
// `stop`, a pipe whose write end the pump closes when the stream ends, and
// never blocks in recv() or send(). The pump's shutdown() of the socket used
// to end those calls, but macOS can miss it while the thread is entering
// recv(), and the pump's join then waited for ever. poll() reports a pipe
// whose write end is closed (POLLIN or POLLHUP) for as long as it stays
// closed, so the stop cannot be missed. False once the stream has ended or
// the wait failed.
bool wait_for(int fd, short events, int stop) {
    std::array<pollfd, 2> fds{{{fd, events, 0}, {stop, POLLIN, 0}}};
    while (poll(fds.data(), fds.size(), -1) < 0)
        if (errno != EINTR)
            return false;
    return fds[1].revents == 0;
}
bool again() {
    return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK;
}
bool reply(int fd, int stop, std::string_view s) {
    while (!s.empty()) {
        if (!wait_for(fd, POLLOUT, stop))
            return false;
        auto n = send(fd, s.data(), s.size(), MSG_DONTWAIT);
        if (n < 0 && again())
            continue;
        if (n <= 0)
            return false;
        s.remove_prefix(static_cast<std::size_t>(n));
    }
    return true;
}
void serve(int fd, int stop, StreamControl& control) {
    std::array<char, 1024> buffer{};
    std::string line;
    for (;;) {
        if (!wait_for(fd, POLLIN, stop))
            return;
        const auto n = recv(fd, buffer.data(), buffer.size(), MSG_DONTWAIT);
        if (n < 0 && again())
            continue;
        if (n <= 0)
            return;
        for (char ch : std::string_view(buffer.data(), static_cast<std::size_t>(n))) {
            if (ch == '\n') {
                if (line.ends_with('\r'))
                    line.pop_back();
                if (!reply(fd, stop, control.request(line) + "\n"))
                    return;
                line.clear();
            } else if (line.size() < max_control_request + 2)
                line.push_back(ch);
        }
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

int main(int argc, char** argv) try {
    if (argc < 7 || std::string_view(argv[1]) != "--control-fd")
        throw std::invalid_argument(
            "Usage: convolver-stream --control-fd FD RATE INPUTS OUTPUTS FILTER [FILTER ...]");
    if constexpr (std::endian::native != std::endian::little)
        throw std::runtime_error("This stream transport requires little-endian float PCM");
    if (isatty(STDIN_FILENO) || isatty(STDOUT_FILENO))
        throw std::invalid_argument("Redirect both PCM streams before starting the player");
    const int fd = positive(argv[2]);
    int type = 0;
    socklen_t length = sizeof(type);
    if (fd < 3 || getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &length) != 0 || type != SOCK_STREAM)
        throw std::invalid_argument("Expected a separate connected stream socket");
    std::signal(SIGPIPE, SIG_IGN);
    HostLayout layout{positive(argv[3]), static_cast<std::size_t>(positive(argv[4])),
                      static_cast<std::size_t>(positive(argv[5]))};
    if (layout.sample_rate > max_sample_rate || layout.inputs > max_channel_count ||
        layout.outputs > max_channel_count)
        throw std::invalid_argument("Stream layout out of range");
    std::vector<std::filesystem::path> files(argv + 6, argv + argc);
    auto first = filter_playback(load_configuration(
        files.front(), ConfigurationSelection{layout.sample_rate, layout.inputs, layout.outputs}));
    first.gains = filter_gains(*first.filter);
    // At zero latency, finish a replacement's entire fade in one full
    // block so a second group's settings cannot overtake its filter.
    const auto frames = std::max<std::size_t>(
        256, (static_cast<std::size_t>(layout.sample_rate) * 256 + 47999) / 48000);
    HostProcessor processor(first, frames);
    StreamControl control(processor, layout, std::move(files));
    std::array<int, 2> stop{};
    if (pipe(stop.data()) != 0)
        throw std::runtime_error(std::string("Could not create the control thread's stop pipe: ") +
                                 std::strerror(errno));
    std::thread worker([&] {
        try {
            serve(fd, stop[0], control);
        } catch (const std::exception& error) {
            std::cerr << "Control stopped: " << error.what() << '\n';
        }
        // Whatever ended the control thread, the controller sees the channel
        // close rather than waiting for a reply that will never come.
        shutdown(fd, SHUT_RDWR);
    });
    // Closing the write end wakes the control thread wherever it waits.
    // The shutdown still closes the channel at once when that thread is
    // busy elsewhere, such as in a load waiting on file I/O, which the stop
    // cannot interrupt: the controller sees the end of the stream then,
    // and the player exits once the load returns.
    const auto finish = [&] {
        shutdown(fd, SHUT_RDWR);
        close(stop[1]);
        worker.join();
        close(stop[0]);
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
