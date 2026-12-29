// SPDX-License-Identifier: GPL-2.0-or-later
#include "stream_channel.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
// After it: windows.h alone brings in the older winsock.h.
#include <algorithm>
#include <array>
#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <limits>
#include <stdexcept>
#include <windows.h>

namespace convolver {
struct StreamChannel::Impl {
    explicit Impl(int number) : socket(static_cast<SOCKET>(number)) {}
    ~Impl() {
        for (const auto event : events)
            if (event != WSA_INVALID_EVENT)
                WSACloseEvent(event);
        if (started)
            WSACleanup();
    }
    SOCKET socket;
    bool started = false;
    // Set by the socket when it can be read or written or has closed, and by
    // stop(), for good.
    std::array<WSAEVENT, 2> events{WSA_INVALID_EVENT, WSA_INVALID_EVENT};
    // After a call that found nothing to do. Windows sets the socket's event
    // again only after such a call, so each wait follows one. False once the
    // stream has ended or the call failed for another reason.
    bool wait() const {
        if (WSAGetLastError() != WSAEWOULDBLOCK ||
            WSAWaitForMultipleEvents(static_cast<DWORD>(events.size()), events.data(), FALSE,
                                     WSA_INFINITE, FALSE) != WSA_WAIT_EVENT_0)
            return false;
        // The first of the two may hide the second, which the next call or
        // wait then finds: stop() closes the socket too.
        WSANETWORKEVENTS ignored{};
        return WSAEnumNetworkEvents(socket, events[0], &ignored) == 0;
    }
};
StreamChannel::StreamChannel(int number) : impl_(std::make_unique<Impl>(number)) {
    WSADATA started{};
    if (WSAStartup(MAKEWORD(2, 2), &started) != 0)
        throw std::runtime_error("Could not start Windows Sockets");
    impl_->started = true;
    int type = 0, length = sizeof(type);
    if (getsockopt(impl_->socket, SOL_SOCKET, SO_TYPE, reinterpret_cast<char*>(&type), &length) !=
            0 ||
        type != SOCK_STREAM)
        throw std::invalid_argument("Expected a connected stream socket");
    for (auto& event : impl_->events)
        event = WSACreateEvent();
    // This makes the socket non-blocking too.
    if (impl_->events[0] == WSA_INVALID_EVENT || impl_->events[1] == WSA_INVALID_EVENT ||
        WSAEventSelect(impl_->socket, impl_->events[0], FD_READ | FD_WRITE | FD_CLOSE) != 0)
        throw std::runtime_error("Could not watch the control channel");
}
StreamChannel::~StreamChannel() = default;
std::size_t StreamChannel::read(std::span<char> into) {
    do {
        const int n = recv(impl_->socket, into.data(), static_cast<int>(into.size()), 0);
        if (n >= 0)
            return static_cast<std::size_t>(n);
    } while (impl_->wait());
    return 0;
}
bool StreamChannel::write(std::string_view bytes) {
    constexpr std::size_t most = std::numeric_limits<int>::max();
    while (!bytes.empty()) {
        const int n =
            send(impl_->socket, bytes.data(), static_cast<int>(std::min(bytes.size(), most)), 0);
        if (n > 0)
            bytes.remove_prefix(static_cast<std::size_t>(n));
        else if (n == 0 || !impl_->wait())
            return false;
    }
    return true;
}
void StreamChannel::close() noexcept {
    shutdown(impl_->socket, SD_BOTH);
}
void StreamChannel::stop() noexcept {
    close();
    WSASetEvent(impl_->events[1]);
}
bool prepare_pcm_streams() {
    for (const DWORD which : {STD_INPUT_HANDLE, STD_OUTPUT_HANDLE}) {
        DWORD mode = 0;
        if (GetConsoleMode(GetStdHandle(which), &mode))
            return false;
    }
    // Otherwise the C runtime translates line ends, and ends at a Ctrl-Z byte.
    return _setmode(_fileno(stdin), _O_BINARY) != -1 && _setmode(_fileno(stdout), _O_BINARY) != -1;
}
} // namespace convolver
