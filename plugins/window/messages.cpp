// SPDX-License-Identifier: GPL-2.0-or-later
#include "messages.hpp"
#include <cerrno>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/types.h>

namespace convolver::window {
namespace {
void put(std::string& out, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<char>((value >> shift) & 0xffu));
}
std::uint32_t get(std::string_view bytes) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i)
        value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i])) << (8 * i);
    return value;
}
bool known(std::uint32_t kind) {
    switch (static_cast<Kind>(kind)) {
    case Kind::hello:
    case Kind::report:
    case Kind::bypass:
    case Kind::size:
    case Kind::shown:
    case Kind::load:
    case Kind::set_bypass:
    case Kind::failed:
    case Kind::closed:
    case Kind::missed:
        return true;
    }
    return false;
}
} // namespace

std::string number(std::uint32_t value) {
    std::string out;
    put(out, value);
    return out;
}
std::optional<std::uint32_t> read_number(std::string_view payload) {
    if (payload.size() != 4)
        return std::nullopt;
    return get(payload);
}
std::string flag(bool on) {
    return std::string(1, on ? '\1' : '\0');
}
std::optional<bool> read_flag(std::string_view payload) {
    if (payload.size() != 1 || (payload[0] != '\0' && payload[0] != '\1'))
        return std::nullopt;
    return payload[0] == '\1';
}
std::string size(Size value) {
    std::string out;
    put(out, value.width);
    put(out, value.height);
    return out;
}
std::optional<Size> read_size(std::string_view payload) {
    if (payload.size() != 8)
        return std::nullopt;
    return Size{get(payload), get(payload.substr(4))};
}

std::string packet(Kind kind, std::string_view payload) {
    if (payload.size() > most_payload)
        throw std::length_error("a window message's payload is too long");
    std::string out;
    out.reserve(4 + payload.size());
    put(out, static_cast<std::uint32_t>(kind));
    out.append(payload);
    return out;
}
std::optional<Message> read_packet(std::string_view bytes) {
    if (bytes.size() < 4 || bytes.size() > 4 + most_payload || !known(get(bytes)))
        return std::nullopt;
    return Message{static_cast<Kind>(get(bytes)), std::string(bytes.substr(4))};
}

bool send(int fd, Kind kind, std::string_view payload, Wait wait) noexcept {
    try {
        const std::string bytes = packet(kind, payload);
        const int flags = MSG_NOSIGNAL | (wait == Wait::never ? MSG_DONTWAIT : 0);
        for (;;) {
            const ssize_t sent = ::send(fd, bytes.data(), bytes.size(), flags);
            if (sent >= 0)
                return static_cast<std::size_t>(sent) == bytes.size();
            if (errno != EINTR)
                return false;
        }
    } catch (...) {
        return false;
    }
}

Received receive(int fd, Message& out) {
    // One byte more than the longest packet, so a longer one is seen as such
    // (MSG_TRUNC gives a packet's real length).
    std::string bytes(4 + most_payload + 1, '\0');
    for (;;) {
        const ssize_t got = ::recv(fd, bytes.data(), bytes.size(), MSG_DONTWAIT | MSG_TRUNC);
        if (got < 0) {
            if (errno == EINTR)
                continue;
            return errno == EAGAIN || errno == EWOULDBLOCK ? Received::nothing : Received::ended;
        }
        if (got == 0)
            return Received::ended;
        const auto length = static_cast<std::size_t>(got);
        auto message = length <= bytes.size()
                           ? read_packet(std::string_view(bytes).substr(0, length))
                           : std::nullopt;
        if (!message)
            return Received::unreadable;
        out = std::move(*message);
        return Received::message;
    }
}
} // namespace convolver::window
