// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype, step 1 of docs/project/plans/
// 2026-12-22-linux-plugin-window.md): the messages between a Convolver
// plug-in on Linux and its window program, the process of its own that shows
// the window's controls inside the host's plug-in window. The plug-in makes
// a socket pair and starts the program with one end (program.hpp); each
// message is one packet on it (SOCK_SEQPACKET), so a message arrives whole
// or not at all and neither side keeps half of one. A packet is the kind,
// four bytes with the low byte first, then the kind's payload.
//
// Internal between a plug-in and the program that ships beside it, as the
// Audio Unit's window properties are (plugins/au/view_properties.hpp): not a
// stable interface. Each side says hello with protocol_version first and
// stops when the other's differs.
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace convolver::window {
inline constexpr std::uint32_t protocol_version = 1;
// The longest payload: well under what a socket's default buffer holds, so
// a packet this long can always be queued for a peer that is reading.
inline constexpr std::size_t most_payload = 64 * 1024;

enum class Kind : std::uint32_t {
    // Both ways, first. Payload: protocol_version (number()).
    hello = 1,
    // From the plug-in. The report as encode_report() gives it
    // (portable/host_report.hpp), which the program reads with
    // decode_report(); empty while the plug-in has none to give.
    report = 2,
    // From the plug-in. Payload: flag(), whether Bypass is on.
    bypass = 3,
    // From the plug-in. Payload: size(), the size the host gave the window.
    size = 4,
    // From the program: its controls are in the host's window. Payload:
    // size(), the size its window needs for its opening content, in the
    // screen's pixels: only the program knows the desktop's scale and its
    // controls' sizes, so the plug-in asks the host for this size once.
    shown = 16,
    // From the program: the path (UTF-8) of the filter file the user chose.
    load = 17,
    // From the program: the user set Bypass. Payload: flag().
    set_bypass = 18,
    // From the program: why it can show no window, as text for the log.
    failed = 19,
    // From the program: the host closed its window with the program's
    // window in it, so the program is ending and is not to be started
    // again for this window. No payload.
    closed = 20,
    // From the program: it could not put its window in the host's this
    // time, because the host's window was no longer there (closed while the
    // program was starting). Payload: text for the log. Unlike `failed`,
    // nothing is held against the next opening.
    missed = 21,
};

struct Message {
    Kind kind = Kind::hello;
    std::string payload;
    bool operator==(const Message&) const = default;
};

// The payloads that are not text or a report, and back; the readers give
// nothing for a payload of another length (or, for a flag, another value).
std::string number(std::uint32_t value);
std::optional<std::uint32_t> read_number(std::string_view payload);
std::string flag(bool on);
std::optional<bool> read_flag(std::string_view payload);
struct Size {
    std::uint32_t width = 0, height = 0;
    bool operator==(const Size&) const = default;
};
std::string size(Size);
std::optional<Size> read_size(std::string_view payload);

// A message as its packet, and back: nothing for a packet shorter than a
// kind, with a kind this version does not know, or longer than most_payload
// allows. packet() throws std::length_error for a payload over most_payload.
std::string packet(Kind kind, std::string_view payload);
std::optional<Message> read_packet(std::string_view bytes);

// Sending and receiving on the socket `fd`.
enum class Wait {
    never,    // The plug-in's side, on the host's UI thread: never block it.
    for_room, // The program's side: wait while the plug-in is busy.
};
// False when the message was not sent: the other side has gone, or with
// Wait::never has stopped reading, or the payload is too long. Never raises
// SIGPIPE.
bool send(int fd, Kind kind, std::string_view payload, Wait wait) noexcept;
enum class Received {
    message,    // `out` holds it.
    nothing,    // Nothing waits to be read.
    ended,      // The other side closed its end.
    unreadable, // The other side sent what read_packet() refuses: stop listening to it.
};
// Never blocks. May throw std::bad_alloc.
Received receive(int fd, Message& out);
} // namespace convolver::window
