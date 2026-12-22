// SPDX-License-Identifier: GPL-2.0-or-later
#include "face.hpp"
#include <cerrno>
#include <charconv>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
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
    bool parent = false, socket = false;
    found.wait = argc == 6 && std::string_view(argv[5]) == "--wait";
    const int paired = found.wait ? 5 : argc;
    for (int i = 1; i + 1 < paired; i += 2) {
        const std::string_view name = argv[i];
        const char* value = argv[i + 1];
        if (name == "--parent")
            parent = parse(value, found.parent);
        else if (name == "--socket")
            socket = parse(value, found.socket);
        else
            return std::nullopt;
    }
    if (paired != 5 || !parent || !socket || found.parent == 0 || found.socket < 0)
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
}

bool Session::woken(std::chrono::milliseconds limit) {
    send(socket_, Kind::woken, {}, Wait::for_room);
    const auto until = std::chrono::steady_clock::now() + limit;
    while (!told_) {
        const auto left =
            std::chrono::ceil<std::chrono::milliseconds>(until - std::chrono::steady_clock::now());
        if (left.count() <= 0)
            return false;
        pollfd readable{socket_, POLLIN, 0};
        const int ready = ::poll(&readable, 1, static_cast<int>(left.count()));
        if (ready < 0 && errno == EINTR)
            continue; // A signal: the time left is worked out again.
        if (ready <= 0)
            return false;
        if (read().ended)
            return false;
    }
    return true;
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
        if (message.kind == Kind::leave && greeted_) {
            update.ended = update.leave = left_ = true;
            return update;
        }
        const auto summary = message.kind == Kind::summary && greeted_
                                 ? read_summary(message.payload)
                                 : std::nullopt;
        if (!summary) {
            // Before hello, unreadable, or a message only the program sends.
            update.ended = true;
            return update;
        }
        told_ = true;
        const Shown before = shown_;
        shown_ = Shown{};
        shown_.bypass = summary->bypass;
        shown_.filter = summary->filter;
        shown_.description = summary->description;
        shown_.status = summary->status;
        shown_.status_help = summary->status_help;
        shown_.bypass_help = summary->bypass_help;
        shown_.headline = summary->headline;
        // As the Windows window orders them: the fix before the cause.
        add_line(shown_.message, "", summary->plays);
        add_line(shown_.message, "", summary->reason);
        add_line(shown_.message, "Fix: ", summary->fix);
        add_line(shown_.message, "Cause: ", summary->cause);
        add_line(shown_.message, "", summary->note);
        update.content = update.content || !(shown_ == before);
        request_ = summary->request;
        if (asked_ && *asked_ != request_) {
            asked_.reset();
            update.choice_over = true;
        }
    }
}

void Session::shown_in_host(Size needs) {
    send(socket_, Kind::shown, size(needs), Wait::for_room);
}
void Session::closed_by_host() {
    send(socket_, Kind::closed, {}, Wait::for_room);
}
void Session::choosing() {
    asked_ = request_;
}
void Session::choose(const std::string& path) {
    // No number: the dialog's project was replaced while it was open.
    if (asked_ && !path.empty() && path.size() <= most_payload - 8)
        send(socket_, Kind::load, request(*asked_, path), Wait::for_room);
    asked_.reset();
}
void Session::set_bypass(bool on) {
    send(socket_, Kind::set_bypass, request(request_, flag(on)), Wait::for_room);
}
void Session::missed(const std::string& why) {
    send(socket_, Kind::missed, why.substr(0, most_payload), Wait::for_room);
}
void Session::fail(const std::string& why) {
    send(socket_, Kind::failed, why.substr(0, most_payload), Wait::for_room);
}
} // namespace convolver::window
