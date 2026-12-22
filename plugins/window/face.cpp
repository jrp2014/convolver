// SPDX-License-Identifier: GPL-2.0-or-later
#include "face.hpp"
#include "host_report.hpp"
#include "window_model.hpp"
#include <charconv>
#include <cstring>
#include <fcntl.h>
#include <string_view>

namespace convolver::window {
namespace {
template <class Number> bool parse(const char* text, Number& out) {
    const std::string_view view(text);
    const auto [end, error] = std::from_chars(view.data(), view.data() + view.size(), out);
    return error == std::errc() && end == view.data() + view.size();
}

void add_line(std::string& text, const char* label, const std::string& words) {
    if (words.empty())
        return;
    if (!text.empty())
        text += '\n';
    text += label;
    text += words;
}
} // namespace

std::optional<Arguments> arguments(int argc, const char* const* argv) {
    Arguments found;
    bool parent = false, socket = false, width = false, height = false;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string_view name = argv[i];
        const char* value = argv[i + 1];
        if (name == "--parent")
            parent = parse(value, found.parent);
        else if (name == "--socket")
            socket = parse(value, found.socket);
        else if (name == "--width")
            width = parse(value, found.size.width);
        else if (name == "--height")
            height = parse(value, found.size.height);
        else
            return std::nullopt;
    }
    if (argc != 9 || !parent || !socket || !width || !height || found.parent == 0 ||
        found.socket < 0 || found.size.width == 0 || found.size.height == 0)
        return std::nullopt;
    return found;
}

Session::Session(int socket) : socket_(socket) {
    // The plug-in gave the socket as an open descriptor, so it would pass to
    // every process a toolkit starts (a web view's helpers, a desktop
    // service): while one of those lived, the plug-in would never see this
    // program end.
    ::fcntl(socket_, F_SETFD, FD_CLOEXEC);
    send(socket_, Kind::hello, number(protocol_version), Wait::for_room);
    show({}); // Until the first report: as with no report to give.
}

void Session::show(const std::string& report_bytes) {
    const auto report = report_bytes.empty() ? std::nullopt : decode_report(report_bytes);
    // This window can load a file; the prototype lists no examples.
    const view::WindowContent content =
        view::window_content(report ? &*report : nullptr, true, false);
    const bool bypass = shown_.bypass;
    shown_ = Shown{};
    shown_.bypass = bypass;
    shown_.filter = content.filter_name;
    shown_.description = view::filter_description(content);
    shown_.status = content.status_name;
    shown_.status_help = content.status_help;
    shown_.bypass_help = content.bypass_help;
    if (const auto top = view::top_message(content)) {
        shown_.headline = top->kind == view::TopKind::notice
                              ? top->headline
                              : std::string(view::kind_word(top->kind)) + ": " + top->headline;
        // As the Windows window orders them: the fix before the cause.
        add_line(shown_.message, "", top->plays);
        add_line(shown_.message, "", top->reason);
        add_line(shown_.message, "Fix: ", top->fix);
        add_line(shown_.message, "Cause: ", top->cause);
        add_line(shown_.message, "", top->note);
    }
}

Session::Update Session::read() {
    Update update;
    Message message;
    for (;;) {
        const Received got = receive(socket_, message);
        if (got == Received::nothing)
            return update;
        if (got != Received::message) {
            update.ended = true;
            return update;
        }
        if (message.kind == Kind::hello) {
            greeted_ = read_number(message.payload) == protocol_version;
            if (!greeted_) {
                update.ended = true;
                return update;
            }
            continue;
        }
        const Shown before = shown_;
        if (message.kind == Kind::report && greeted_) {
            show(message.payload);
        } else if (const auto on = read_flag(message.payload);
                   message.kind == Kind::bypass && greeted_ && on) {
            shown_.bypass = *on;
        } else if (const auto size = read_size(message.payload);
                   message.kind == Kind::size && greeted_ && size && size->width && size->height) {
            update.size = *size;
        } else {
            // Before hello, unreadable, or a message only the program sends.
            update.ended = true;
            return update;
        }
        update.content = update.content || !(shown_ == before);
    }
}

void Session::shown_in_host(Size needs) {
    send(socket_, Kind::shown, size(needs), Wait::for_room);
}
void Session::closed_by_host() {
    send(socket_, Kind::closed, {}, Wait::for_room);
}
void Session::choose(const std::string& path) {
    if (!path.empty() && path.size() <= most_payload)
        send(socket_, Kind::load, path, Wait::for_room);
}
void Session::set_bypass(bool on) {
    send(socket_, Kind::set_bypass, flag(on), Wait::for_room);
}
void Session::missed(const std::string& why) {
    send(socket_, Kind::missed, why.substr(0, most_payload), Wait::for_room);
}
void Session::fail(const std::string& why) {
    send(socket_, Kind::failed, why.substr(0, most_payload), Wait::for_room);
}
} // namespace convolver::window
