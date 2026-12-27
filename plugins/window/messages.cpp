// SPDX-License-Identifier: GPL-2.0-or-later
#include "messages.hpp"
#include <algorithm>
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
    case Kind::summary:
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

std::string clipped(std::string_view text, std::size_t most) {
    if (text.size() <= most)
        return std::string(text);
    static constexpr std::string_view ellipsis = "\xe2\x80\xa6";
    std::size_t keep = most > ellipsis.size() ? most - ellipsis.size() : 0;
    // Not in the middle of a character: back to the start of the one cut.
    while (keep > 0 && (static_cast<unsigned char>(text[keep]) & 0xc0u) == 0x80u)
        --keep;
    std::string out(text.substr(0, keep));
    if (most >= ellipsis.size())
        out += ellipsis;
    return out;
}

namespace {
void put_wide(std::string& out, std::uint64_t value) {
    put(out, static_cast<std::uint32_t>(value & 0xffffffffu));
    put(out, static_cast<std::uint32_t>(value >> 32));
}
std::uint64_t get_wide(std::string_view bytes) {
    return get(bytes) | (static_cast<std::uint64_t>(get(bytes.substr(4))) << 32);
}
void put_text(std::string& out, std::string_view text, std::size_t most) {
    const std::string cut = clipped(text, most);
    put(out, static_cast<std::uint32_t>(cut.size()));
    out += cut;
}
bool get_text(std::string_view& rest, std::string& text, std::size_t most) {
    if (rest.size() < 4)
        return false;
    const std::size_t length = get(rest);
    if (length > most || rest.size() - 4 < length)
        return false;
    text.assign(rest.substr(4, length));
    rest.remove_prefix(4 + length);
    return true;
}
// Every text with its limit, in the order sent.
template <class S, class Each> bool texts(S& s, Each&& each) {
    return each(s.filter, most_name) && each(s.description, most_name) &&
           each(s.status, most_name) && each(s.status_help, most_text) &&
           each(s.headline, most_text) && each(s.plays, most_text) && each(s.reason, most_text) &&
           each(s.fix, most_text) && each(s.cause, most_text) && each(s.note, most_text) &&
           each(s.bypass_help, most_text);
}
// Whether a send or a read that does not wait had nothing to do. POSIX
// lets the two numbers be one, as they are on Linux, or two.
bool would_wait(int error) noexcept {
#if EAGAIN == EWOULDBLOCK
    return error == EAGAIN;
#else
    return error == EAGAIN || error == EWOULDBLOCK;
#endif
}
} // namespace

std::string summary(const Summary& s) {
    std::string out;
    put_wide(out, s.request);
    out += flag(s.bypass);
    texts(s, [&](const std::string& text, std::size_t most) {
        put_text(out, text, most);
        return true;
    });
    return out;
}

std::optional<Summary> read_summary(std::string_view payload) {
    if (payload.size() < 9)
        return std::nullopt;
    Summary s;
    s.request = get_wide(payload);
    const auto bypass = read_flag(payload.substr(8, 1));
    if (!bypass)
        return std::nullopt;
    s.bypass = *bypass;
    std::string_view rest = payload.substr(9);
    if (!texts(s,
               [&](std::string& text, std::size_t most) { return get_text(rest, text, most); }) ||
        !rest.empty())
        return std::nullopt;
    return s;
}

std::string request(std::uint64_t number, std::string_view what) {
    std::string out;
    put_wide(out, number);
    out += what;
    return out;
}

std::optional<Request> read_request(std::string_view payload) {
    if (payload.size() < 8)
        return std::nullopt;
    return Request{get_wide(payload), std::string(payload.substr(8))};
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

Sent send(int fd, Kind kind, std::string_view payload, Wait wait) noexcept {
    try {
        const std::string bytes = packet(kind, payload);
        const int flags = MSG_NOSIGNAL | (wait == Wait::never ? MSG_DONTWAIT : 0);
        for (;;) {
            const ssize_t sent = ::send(fd, bytes.data(), bytes.size(), flags);
            if (sent >= 0)
                return static_cast<std::size_t>(sent) == bytes.size() ? Sent::sent : Sent::gone;
            if (would_wait(errno))
                return Sent::no_room;
            if (errno != EINTR)
                return Sent::gone;
        }
    } catch (...) {
        return Sent::gone;
    }
}

Received receive(int fd, Message& out) {
    // One byte more than the longest packet, so a longer one is seen as such
    // (MSG_TRUNC gives a packet's real length). Peek first so idle polls do
    // not allocate 65 KiB on every tick.
    bool reset = false;
    std::size_t packet_size = 0;
    for (;;) {
        char probe = 0;
        const ssize_t peeked = ::recv(fd, &probe, 1, MSG_PEEK | MSG_TRUNC | MSG_DONTWAIT);
        if (peeked < 0) {
            if (errno == EINTR)
                continue;
            // The other side closed with something of ours unread: Linux
            // says so once, before the messages it sent ahead of closing
            // (a program's reason for ending), which are still to be read.
            if (errno == ECONNRESET && !reset) {
                reset = true;
                continue;
            }
            return would_wait(errno) ? Received::nothing : Received::ended;
        }
        if (peeked == 0)
            return Received::ended;
        packet_size = static_cast<std::size_t>(peeked);
        break;
    }
    const std::size_t capacity = std::min<std::size_t>(packet_size, 4 + most_payload + 1);
    std::string bytes(capacity, '\0');
    for (;;) {
        const ssize_t got = ::recv(fd, bytes.data(), bytes.size(), MSG_DONTWAIT | MSG_TRUNC);
        if (got < 0) {
            if (errno == EINTR)
                continue;
            if (errno == ECONNRESET && !reset) {
                reset = true;
                continue;
            }
            return would_wait(errno) ? Received::nothing : Received::ended;
        }
        if (got == 0)
            return Received::ended;
        const auto length = static_cast<std::size_t>(got);
        auto message = length <= 4 + most_payload && length <= bytes.size()
                           ? read_packet(std::string_view(bytes).substr(0, length))
                           : std::nullopt;
        if (!message)
            return Received::unreadable;
        out = std::move(*message);
        return Received::message;
    }
}
} // namespace convolver::window
