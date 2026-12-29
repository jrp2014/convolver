// SPDX-License-Identifier: GPL-2.0-or-later
#include "stream_channel.hpp"
#include <array>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

namespace convolver {
namespace {
bool again() {
    return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK;
}
} // namespace
struct StreamChannel::Impl {
    explicit Impl(int number) : fd(number) {}
    ~Impl() {
        close_stop_write();
        if (stop_read >= 0)
            ::close(stop_read);
    }
    void close_stop_write() noexcept {
        if (const int w = stop_write.exchange(-1, std::memory_order_acq_rel); w >= 0)
            ::close(w);
    }
    int fd;
    int stop_read = -1;
    std::atomic<int> stop_write{-1};
    // ROBUST-26: the control thread waits in poll() for the socket and for
    // `stopping`, a pipe whose write end stop() closes when the stream ends, and
    // never blocks in recv() or send(). The pump's shutdown() of the socket used
    // to end those calls, but macOS can miss it while the thread is entering
    // recv(), and the pump's join then waited for ever. poll() reports a pipe
    // whose write end is closed (POLLIN or POLLHUP) for as long as it stays
    // closed, so the stop cannot be missed. False once the stream has ended or
    // the wait failed.
    bool wait_for(short events) const {
        std::array<pollfd, 2> fds{{{fd, events, 0}, {stop_read, POLLIN, 0}}};
        while (poll(fds.data(), fds.size(), -1) < 0)
            if (errno != EINTR)
                return false;
        return fds[1].revents == 0;
    }
};
StreamChannel::StreamChannel(int number) : impl_(std::make_unique<Impl>(number)) {
    int type = 0;
    socklen_t length = sizeof(type);
    if (number < 3 || getsockopt(number, SOL_SOCKET, SO_TYPE, &type, &length) != 0 ||
        type != SOCK_STREAM)
        throw std::invalid_argument("Expected a separate connected stream socket");
    int fds[2]{-1, -1};
    if (pipe(fds) != 0)
        throw std::runtime_error(std::string("Could not create the control thread's stop pipe: ") +
                                 std::strerror(errno));
    impl_->stop_read = fds[0];
    impl_->stop_write.store(fds[1], std::memory_order_release);
}
StreamChannel::~StreamChannel() = default;
std::size_t StreamChannel::read(std::span<char> into) {
    while (impl_->wait_for(POLLIN)) {
        const auto n = recv(impl_->fd, into.data(), into.size(), MSG_DONTWAIT);
        if (n >= 0)
            return static_cast<std::size_t>(n);
        if (!again())
            break;
    }
    return 0;
}
bool StreamChannel::write(std::string_view bytes) {
    while (!bytes.empty()) {
        if (!impl_->wait_for(POLLOUT))
            return false;
        const auto n = send(impl_->fd, bytes.data(), bytes.size(), MSG_DONTWAIT);
        if (n < 0 && again())
            continue;
        if (n <= 0)
            return false;
        bytes.remove_prefix(static_cast<std::size_t>(n));
    }
    return true;
}
void StreamChannel::close() noexcept {
    shutdown(impl_->fd, SHUT_RDWR);
}
void StreamChannel::stop() noexcept {
    close();
    impl_->close_stop_write();
}
bool prepare_pcm_streams() {
    return !isatty(STDIN_FILENO) && !isatty(STDOUT_FILENO);
}
} // namespace convolver
