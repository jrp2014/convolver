// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-21: convolver-stream's control channel, a connected stream socket the
// program that starts it hands down, and the player's standard streams.
// stream_channel_posix.cpp and stream_channel_windows.cpp implement it.
#include <cstddef>
#include <memory>
#include <span>
#include <string_view>

namespace convolver {
class StreamChannel {
  public:
    // The socket this process inherited under that number, a descriptor or, on
    // Windows, a SOCKET. Throws std::invalid_argument for anything else.
    explicit StreamChannel(int number);
    ~StreamChannel();
    StreamChannel(const StreamChannel&) = delete;
    StreamChannel& operator=(const StreamChannel&) = delete;
    // Control thread: waits for a request's bytes and gives how many came, or
    // 0 once either side has closed the channel.
    std::size_t read(std::span<char> into);
    // Control thread: false once either side has closed the channel.
    bool write(std::string_view bytes);
    // Any thread: the controller sees the end of the channel at once, even
    // while the control thread is busy elsewhere, such as in a load.
    void close() noexcept;
    // The pump, once: closes the channel and ends whatever wait the control
    // thread is in or enters later.
    void stop() noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
// Before the first sample: the standard streams carry PCM unchanged. False when
// either is a terminal.
bool prepare_pcm_streams();
} // namespace convolver
