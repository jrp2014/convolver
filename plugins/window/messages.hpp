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
// Who owns which state, how long it is valid and what a request's number
// means is in the plan's "Who owns what"; this file follows it.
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
inline constexpr std::uint32_t protocol_version = 2;
// The longest payload: well under what a socket's default buffer holds, so
// a packet this long can always be queued for a peer that is reading.
inline constexpr std::size_t most_payload = 64 * 1024;

enum class Kind : std::uint32_t {
    // Both ways, first. Payload: protocol_version (number()).
    hello = 1,
    // From the plug-in: everything the window shows (summary()), whole each
    // time, so a later one replaces an earlier one and none depends on
    // another having arrived.
    summary = 2,
    // From the plug-in: the host is taking the view out of its window, so
    // the program takes everything of its own out of that window (the
    // holder as well, see embed_x11.hpp) and ends. No payload. A program
    // whose socket only closes leaves the holder, for a watcher or a later
    // start to use.
    leave = 3,
    // From the program: its controls are in the host's window. Payload:
    // size(), the size its window needs for its opening content, in the
    // screen's pixels: only the program knows the desktop's scale and its
    // controls' sizes, so the plug-in asks the host for this size once.
    shown = 16,
    // From the program: the filter file the user chose. Payload:
    // request(), the request number the file dialog was opened under and
    // the path (UTF-8).
    load = 17,
    // From the program: the user set Bypass. Payload: request(), the
    // newest request number the program has and flag().
    set_bypass = 18,
    // From the program: why no window can be shown in this host's run at
    // all (no display), as text for the log. A toolkit that ends the
    // program itself says nothing: the plug-in sees a program that ended.
    failed = 19,
    // From the program: the host closed its window with the program's
    // window in it, so the program is ending. No payload.
    closed = 20,
    // From the program: it could not put its window in the host's this
    // time, because the host's window was no longer there (closed while the
    // program was starting). Payload: text for the log. Unlike `failed`,
    // nothing is held against the next opening.
    missed = 21,
    // From a program started to wait (a watcher, the plan's "One
    // opening"): the host has shown its window again, so the program is
    // now starting its own and wants the summary. No payload.
    woken = 22,
};

struct Message {
    Kind kind = Kind::hello;
    std::string payload;
    bool operator==(const Message&) const = default;
};

// The small payloads, and back; the readers give nothing for a payload of
// another length (or, for a flag, another value).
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

// What the window shows, which the plug-in works out from its report with
// the shared window model (summary.hpp) and sends whole. Each text has a
// limit, and the limits together are less than one packet holds, so what
// plays, what was refused, why and how to recover always arrive, however
// long the filter list behind them.
struct Summary {
    // Changes when the opening starts, when the project is restored and
    // when a file choice has been dealt with: a request from the window
    // says which number it was made under.
    std::uint64_t request = 0;
    bool bypass = false;
    std::string filter;      // The heading: the filter's name, or "No filter loaded".
    std::string description; // "2 in → 2 out · 48000 Hz · 1.37 s long"; empty without a filter.
    std::string status;      // The status word, "Active".
    std::string status_help; // Its tooltip: what it means and when it clears.
    // The problems area: "Problem: Could not load “a.wav”." (the kind as a
    // screen reader should hear it, then the headline), and under it what
    // still plays, the reason, the fix, the cause and a note. All empty
    // when there is nothing to say.
    std::string headline, plays, reason, fix, cause, note;
    std::string bypass_help; // Bypass's tooltip: what bypass plays.
    bool operator==(const Summary&) const = default;
};
// The limits, in bytes of UTF-8: `most_name` for the filter, the
// description and the status word, `most_text` for each other text.
inline constexpr std::size_t most_name = 1024;
inline constexpr std::size_t most_text = 4096;
static_assert(3 * most_name + 8 * most_text + 11 * 4 + 9 <= most_payload,
              "a summary must fit one packet whatever its texts");
// `text` if it is within `most` bytes, else its start, cut between
// characters, with an ellipsis: `most` bytes or fewer.
std::string clipped(std::string_view text, std::size_t most);
// The payload, with each text clipped to its limit, and back: nothing for
// bytes that are not a summary.
std::string summary(const Summary&);
std::optional<Summary> read_summary(std::string_view payload);

// A request from the window: the request number it was made under, then
// what is asked (a path, or a flag()).
struct Request {
    std::uint64_t number = 0;
    std::string what;
    bool operator==(const Request&) const = default;
};
std::string request(std::uint64_t number, std::string_view what);
std::optional<Request> read_request(std::string_view payload);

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
enum class Sent {
    sent,
    // With Wait::never: the other side is not reading just now. Nothing
    // was sent; the same or a newer message can be tried later.
    no_room,
    gone, // The other side has gone, or the payload is too long.
};
// Never raises SIGPIPE.
Sent send(int fd, Kind kind, std::string_view payload, Wait wait) noexcept;
enum class Received {
    message,    // `out` holds it.
    nothing,    // Nothing waits to be read.
    ended,      // The other side closed its end.
    unreadable, // The other side sent what read_packet() refuses: stop listening to it.
};
// Never blocks. May throw std::bad_alloc.
Received receive(int fd, Message& out);
} // namespace convolver::window
