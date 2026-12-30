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
    case Kind::edit:
    case Kind::press:
    case Kind::act:
    case Kind::load_beside:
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
// A slider and a menu, each text with its limit, in the order sent.
template <class S, class Each> bool slider_texts(S& s, Each&& each) {
    return each(s.name, most_short) && each(s.unit, most_short) && each(s.low, most_short) &&
           each(s.high, most_short) && each(s.middle, most_short) && each(s.text, most_short) &&
           each(s.spoken, most_short) && each(s.slider_help, most_name) &&
           each(s.box_help, most_name) && each(s.note, most_name) && each(s.note_room, most_name);
}
void put_slider(std::string& out, const Slider& s) {
    put(out, s.position > whole ? whole : s.position);
    out += flag(s.takes);
    slider_texts(s, [&](const std::string& text, std::size_t most) {
        put_text(out, text, most);
        return true;
    });
}
bool get_slider(std::string_view& rest, Slider& s) {
    if (rest.size() < 5)
        return false;
    s.position = get(rest);
    const auto takes = read_flag(rest.substr(4, 1));
    if (s.position > whole || !takes)
        return false;
    s.takes = *takes;
    rest.remove_prefix(5);
    return slider_texts(
        s, [&](std::string& text, std::size_t most) { return get_text(rest, text, most); });
}
// More entries than the limit are not sent, and the chosen one is then
// the last sent at most: a menu that long is not one of Convolver's.
void put_menu(std::string& out, const Menu& m) {
    const std::size_t count = m.entries.size() < most_entries ? m.entries.size() : most_entries;
    put_text(out, m.name, most_short);
    put_text(out, m.help, most_name);
    put_text(out, m.note, most_name);
    put_text(out, m.note_room, most_name);
    put(out, static_cast<std::uint32_t>(count));
    for (std::size_t i = 0; i < count; ++i)
        put_text(out, m.entries[i], most_short);
    put(out, count == 0 ? 0 : m.chosen < count ? m.chosen : static_cast<std::uint32_t>(count - 1));
}
bool get_menu(std::string_view& rest, Menu& m) {
    if (!get_text(rest, m.name, most_short) || !get_text(rest, m.help, most_name) ||
        !get_text(rest, m.note, most_name) || !get_text(rest, m.note_room, most_name) ||
        rest.size() < 4)
        return false;
    const std::size_t count = get(rest);
    rest.remove_prefix(4);
    if (count > most_entries)
        return false;
    m.entries.assign(count, {});
    for (auto& entry : m.entries)
        if (!get_text(rest, entry, most_short))
            return false;
    if (rest.size() < 4)
        return false;
    m.chosen = get(rest);
    rest.remove_prefix(4);
    return count == 0 ? m.chosen == 0 : m.chosen < count;
}
template <class S, class Each> bool tick_box_texts(S& s, Each&& each) {
    return each(s.name, most_short) && each(s.help, most_name) && each(s.note, most_name) &&
           each(s.note_room, most_name);
}
void put_tick_box(std::string& out, const TickBox& b) {
    out += flag(b.ticked);
    tick_box_texts(b, [&](const std::string& text, std::size_t most) {
        put_text(out, text, most);
        return true;
    });
}
bool get_tick_box(std::string_view& rest, TickBox& b) {
    const auto ticked = read_flag(rest.substr(0, 1));
    if (!ticked)
        return false;
    b.ticked = *ticked;
    rest.remove_prefix(1);
    return tick_box_texts(
        b, [&](std::string& text, std::size_t most) { return get_text(rest, text, most); });
}
template <class S, class Each> bool speaker_texts(S& s, Each&& each) {
    return each(s.name, most_short) && each(s.text, most_name) && each(s.whole, most_text) &&
           each(s.text_room, most_name) && each(s.reset, most_short) &&
           each(s.reset_help, most_name) && each(s.box, most_short) &&
           each(s.box_help, most_name) && each(s.yes, most_short) && each(s.no, most_short);
}
void put_speakers(std::string& out, const Speakers& s) {
    out += flag(s.resets);
    out += flag(s.ticked);
    put(out, s.asks);
    speaker_texts(s, [&](const std::string& text, std::size_t most) {
        put_text(out, text, most);
        return true;
    });
}
bool get_speakers(std::string_view& rest, Speakers& s) {
    if (rest.size() < 6)
        return false;
    const auto resets = read_flag(rest.substr(0, 1)), ticked = read_flag(rest.substr(1, 1));
    if (!resets || !ticked)
        return false;
    s.resets = *resets;
    s.ticked = *ticked;
    s.asks = get(rest.substr(2));
    rest.remove_prefix(6);
    return speaker_texts(
        s, [&](std::string& text, std::size_t most) { return get_text(rest, text, most); });
}
// EDGE-4: the comparison and the filter menu. A flag is a byte, a list its
// length and then its entries.
bool get_flag(std::string_view& rest, bool& value) {
    const auto read = read_flag(rest.substr(0, 1));
    if (!read)
        return false;
    value = *read;
    rest.remove_prefix(1);
    return true;
}
template <class S, class Flag, class Text> bool side(S& s, Flag&& flags, Text&& each) {
    return flags(s.plays) && flags(s.enabled) && each(s.title, most_name) &&
           each(s.detail, most_name) && each(s.help, most_name) && each(s.spoken, most_name) &&
           each(s.act, most_act);
}
template <class S, class Flag, class Text> bool box(S& s, Flag&& flags, Text&& each) {
    return flags(s.shown) && flags(s.enabled) && flags(s.ticked) && each(s.name, most_short) &&
           each(s.help, most_name) && each(s.tick, most_act) && each(s.untick, most_act);
}
template <class S, class Flag, class Text> bool compared(S& s, Flag&& flags, Text&& each) {
    return flags(s.shown) && each(s.question, most_short) && side(s.sides[0], flags, each) &&
           side(s.sides[1], flags, each) && box(s.levels, flags, each) &&
           box(s.timing, flags, each);
}
template <class S, class Flag, class Text> bool item(S& s, Flag&& flags, Text&& each) {
    return flags(s.enabled) && flags(s.checked) && flags(s.separated) && each(s.title, most_name) &&
           each(s.help, most_name) && each(s.act, most_act);
}
template <class S, class Text> bool menu_texts(S& s, Text&& each) {
    return each(s.name, most_short) && each(s.help, most_name) &&
           each(s.beside_title, most_short) && each(s.asks, most_name) && each(s.now, most_name) &&
           each(s.asks_help, most_name) && each(s.yes, most_short) && each(s.no, most_short);
}
void put_filters(std::string& out, const Compared& c, const FilterMenu& m) {
    const auto flags = [&](bool value) {
        out += flag(value);
        return true;
    };
    const auto each = [&](const std::string& text, std::size_t most) {
        put_text(out, text, most);
        return true;
    };
    compared(c, flags, each);
    menu_texts(m, each);
    const std::size_t count = std::min(m.items.size(), most_items);
    put(out, static_cast<std::uint32_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        out.push_back(static_cast<char>(m.items[i].does));
        item(m.items[i], flags, each);
    }
}
bool get_filters(std::string_view& rest, Compared& c, FilterMenu& m) {
    const auto flags = [&](bool& value) { return get_flag(rest, value); };
    const auto each = [&](std::string& text, std::size_t most) {
        return get_text(rest, text, most);
    };
    if (!compared(c, flags, each) || !menu_texts(m, each) || rest.size() < 4)
        return false;
    const std::size_t count = get(rest);
    rest.remove_prefix(4);
    if (count > most_items)
        return false;
    m.items.assign(count, {});
    for (auto& one : m.items) {
        if (rest.empty() || static_cast<unsigned char>(rest[0]) >
                                static_cast<unsigned char>(FilterItem::Does::name))
            return false;
        one.does = static_cast<FilterItem::Does>(rest[0]);
        rest.remove_prefix(1);
        if (!item(one, flags, each))
            return false;
    }
    return true;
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
    out.push_back(static_cast<char>(s.mark));
    out.push_back(static_cast<char>(s.tone));
    texts(s, [&](const std::string& text, std::size_t most) {
        put_text(out, text, most);
        return true;
    });
    put_slider(out, s.gain);
    put_slider(out, s.mix);
    put_slider(out, s.width);
    put_menu(out, s.gain_mode);
    put_menu(out, s.latency);
    put_tick_box(out, s.match_loudness);
    put_tick_box(out, s.report_filter_delay);
    put_speakers(out, s.speakers);
    put_filters(out, s.compared, s.filter_menu);
    put_text(out, s.said, most_name);
    put(out, s.said_count);
    put(out, s.refused);
    put_wide(out, s.since);
    return out;
}

std::optional<Summary> read_summary(std::string_view payload) {
    if (payload.size() < 11)
        return std::nullopt;
    Summary s;
    s.request = get_wide(payload);
    const auto bypass = read_flag(payload.substr(8, 1));
    if (!bypass)
        return std::nullopt;
    s.bypass = *bypass;
    const auto mark = static_cast<unsigned char>(payload[9]);
    const auto tone = static_cast<unsigned char>(payload[10]);
    if (mark > static_cast<unsigned char>(Mark::empty) ||
        tone > static_cast<unsigned char>(Tone::warning))
        return std::nullopt;
    s.mark = static_cast<Mark>(mark);
    s.tone = static_cast<Tone>(tone);
    std::string_view rest = payload.substr(11);
    if (!texts(s,
               [&](std::string& text, std::size_t most) { return get_text(rest, text, most); }) ||
        !get_slider(rest, s.gain) || !get_slider(rest, s.mix) || !get_slider(rest, s.width) ||
        !get_menu(rest, s.gain_mode) || !get_menu(rest, s.latency) ||
        !get_tick_box(rest, s.match_loudness) || !get_tick_box(rest, s.report_filter_delay) ||
        !get_speakers(rest, s.speakers) || !get_filters(rest, s.compared, s.filter_menu) ||
        !get_text(rest, s.said, most_name) || rest.size() != 16)
        return std::nullopt;
    s.said_count = get(rest);
    s.refused = get(rest.substr(4));
    s.since = get_wide(rest.substr(8));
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

std::string edit(const Edit& e) {
    std::string out;
    out.push_back(static_cast<char>(e.setting));
    out.push_back(static_cast<char>(e.action));
    if (e.action == Edit::Action::move)
        put(out, e.position);
    else if (e.action == Edit::Action::choose)
        put(out, e.entry);
    else if (e.action == Edit::Action::typed)
        out += e.text;
    return out;
}

std::optional<Edit> read_edit(std::string_view what) {
    if (what.size() < 2)
        return std::nullopt;
    Edit e;
    const auto setting = static_cast<unsigned char>(what[0]);
    const auto action = static_cast<unsigned char>(what[1]);
    if (setting >= setting_count)
        return std::nullopt;
    e.setting = static_cast<Setting>(setting);
    e.action = static_cast<Edit::Action>(action);
    const bool menu = is_menu(e.setting), box = is_box(e.setting), slider = !menu && !box;
    const std::string_view rest = what.substr(2);
    switch (e.action) {
    case Edit::Action::begin:
    case Edit::Action::end:
    case Edit::Action::reset:
        return slider && rest.empty() ? std::optional(e) : std::nullopt;
    case Edit::Action::move:
        if (!slider || rest.size() != 4 || get(rest) > whole)
            return std::nullopt;
        e.position = get(rest);
        return e;
    case Edit::Action::choose:
        if (!menu || rest.size() != 4)
            return std::nullopt;
        e.entry = get(rest);
        return e;
    case Edit::Action::typed:
        if (!slider || rest.size() > most_short)
            return std::nullopt;
        e.text = rest;
        return e;
    case Edit::Action::tick:
    case Edit::Action::untick:
        return box && rest.empty() ? std::optional(e) : std::nullopt;
    }
    return std::nullopt;
}

std::string press(const Press& p) {
    std::string out;
    out.push_back(static_cast<char>(p.what));
    put(out, p.asks);
    return out;
}

std::optional<Press> read_press(std::string_view what) {
    if (what.size() != 5)
        return std::nullopt;
    const auto pressed = static_cast<unsigned char>(what[0]);
    if (pressed < static_cast<unsigned char>(Press::What::reset) ||
        pressed > static_cast<unsigned char>(Press::What::no))
        return std::nullopt;
    return Press{static_cast<Press::What>(pressed), get(what.substr(1))};
}

std::string act(const Act& a) {
    std::string out;
    put_text(out, a.act, most_act);
    put_text(out, a.name, most_name);
    return out;
}

std::optional<Act> read_act(std::string_view what) {
    Act a;
    if (!get_text(what, a.act, most_act) || !get_text(what, a.name, most_name) || !what.empty() ||
        a.act.empty())
        return std::nullopt;
    return a;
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
