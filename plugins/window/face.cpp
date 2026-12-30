// SPDX-License-Identifier: GPL-2.0-or-later
#include "face.hpp"
#include <algorithm>
#include <charconv>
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
    bool parent = false, socket = false;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string_view name = argv[i];
        const char* value = argv[i + 1];
        if (name == "--parent")
            parent = parse(value, found.parent);
        else if (name == "--socket")
            socket = parse(value, found.socket);
        else
            return std::nullopt;
    }
    if (argc != 5 || !parent || !socket || found.parent == 0 || found.socket < 0)
        return std::nullopt;
    return found;
}

Session::Session(int socket) : socket_(socket) {
    // The plug-in gave the socket as an open descriptor, so it would pass to
    // every process a toolkit starts (a desktop
    // service): while one of those lived, the plug-in would never see this
    // program end.
    ::fcntl(socket_, F_SETFD, FD_CLOEXEC);
    send(socket_, Kind::hello, number(protocol_version), Wait::for_room);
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
        const auto summary = message.kind == Kind::summary && greeted_
                                 ? read_summary(message.payload)
                                 : std::nullopt;
        if (!summary) {
            // Before hello, unreadable, or a message only the program sends.
            update.ended = true;
            return update;
        }
        const Shown before = shown_;
        shown_ = Shown{};
        shown_.bypass = summary->bypass;
        shown_.filter = summary->filter;
        shown_.description = summary->description;
        shown_.status = summary->status;
        shown_.status_help = summary->status_help;
        shown_.mark = summary->mark;
        shown_.tone = summary->tone;
        shown_.bypass_help = summary->bypass_help;
        shown_.headline = summary->headline;
        // As the Windows window orders them: the fix before the cause.
        add_line(shown_.message, "", summary->plays);
        add_line(shown_.message, "", summary->reason);
        add_line(shown_.message, fix_label, summary->fix);
        add_line(shown_.message, cause_label, summary->cause);
        add_line(shown_.message, "", summary->note);
        shown_.gain = summary->gain;
        shown_.mix = summary->mix;
        shown_.width = summary->width;
        shown_.gain_mode = summary->gain_mode;
        shown_.latency = summary->latency;
        shown_.match_loudness = summary->match_loudness;
        shown_.report_filter_delay = summary->report_filter_delay;
        shown_.speakers = summary->speakers;
        shown_.compared = summary->compared;
        shown_.filter_menu = summary->filter_menu;
        yes_ = shown_.speakers.yes;
        no_ = shown_.speakers.no;
        asks_ = shown_.speakers.asks;
        // A name is asked for no longer once the item it is for has gone
        // (other filters), the project was restored or the window hidden, or
        // the plug-in asks something itself.
        const auto& items = shown_.filter_menu.items;
        const bool asks = !no_.empty() && asks_ != answered_;
        if (summary->request != naming_request_ || asks ||
            std::none_of(items.begin(), items.end(), [this](const FilterItem& item) {
                return item.does == FilterItem::Does::name && item.act == naming_;
            }))
            naming_.clear();
        buttons();
        shown_.said = summary->said;
        // A slider the user holds stays where the user has it, unless it
        // no longer takes changes: then the hold is over. Nor does it stay
        // once the project has been restored since the drag began (the
        // plug-in says from which request number it takes changes): the
        // slider shows what the plug-in has, and what is left of the drag
        // goes under the number it began with, which the plug-in drops.
        // Another reason for a new number (a file choice dealt with)
        // leaves the drag as it is, as the plug-in does.
        if (held_) {
            Slider* held = slider(*held_);
            if (!held || !held->takes)
                held_.reset();
            else if (held_request_ >= summary->since)
                held->position = held_at_;
        }
        // The answer to text entered in a box is shown even when it is
        // what the window showed before: the box then holds the user's
        // text, not the setting's.
        update.content = update.content || !(shown_ == before) || entered_;
        entered_ = false;
        update.say = update.say ||
                     (said_count_ && summary->said_count != *said_count_ && !summary->said.empty());
        update.refused = update.refused || (refused_ && summary->refused != *refused_);
        said_count_ = summary->said_count;
        refused_ = summary->refused;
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
    if (closed_)
        return;
    closed_ = true;
    send(socket_, Kind::closed, {}, Wait::for_room);
}
void Session::choosing(bool beside) {
    asked_ = request_;
    beside_ = beside;
}
void Session::choose(const std::string& path) {
    // No number: the plug-in has already retired this dialog.
    if (asked_ && !path.empty() && path.size() <= most_payload - 8)
        send(socket_, beside_ ? Kind::load_beside : Kind::load, request(*asked_, path),
             Wait::for_room);
    asked_.reset();
}
void Session::set_bypass(bool on) {
    // The window shows the user's change from now on. The plug-in answers
    // every change with what it then has, and where it did not take this
    // one (the project was restored after it was made) that differs from
    // what the window shows, though not from what the plug-in last said:
    // read() compares with this, so the face puts the plug-in's value back.
    shown_.bypass = on;
    send(socket_, Kind::set_bypass, request(request_, flag(on)), Wait::for_room);
}
Slider* Session::slider(Setting setting) noexcept {
    return setting == Setting::gain    ? &shown_.gain
           : setting == Setting::mix   ? &shown_.mix
           : setting == Setting::width ? &shown_.width
                                       : nullptr;
}
void Session::send_edit(const Edit& edit, std::uint64_t number) {
    send(socket_, Kind::edit, request(number, window::edit(edit)), Wait::for_room);
}
void Session::slider_held(Setting setting) {
    Slider* held = slider(setting);
    if (!held || !held->takes)
        return;
    // Another slider's hold ends first: one change is open at a time. So
    // does a hold of this one whose release never came (the host took
    // the window away under the pointer) once the request number has
    // moved on: this press begins a change under the number of now.
    if (held_ && (*held_ != setting || held_request_ != request_))
        slider_released(*held_);
    if (held_)
        return;
    held_ = setting;
    held_at_ = held->position;
    held_request_ = request_;
    send_edit({setting, Edit::Action::begin, 0, 0, {}}, request_);
}
void Session::slider_moved(Setting setting, std::uint32_t position) {
    Slider* moved = slider(setting);
    if (!moved || !moved->takes)
        return;
    position = position > whole ? whole : position;
    moved->position = position;
    if (held_ == setting)
        held_at_ = position;
    send_edit({setting, Edit::Action::move, position, 0, {}},
              held_ == setting ? held_request_ : request_);
}
void Session::slider_released(Setting setting) {
    if (held_ != setting)
        return;
    held_.reset();
    send_edit({setting, Edit::Action::end, 0, 0, {}}, held_request_);
}
void Session::slider_reset(Setting setting) {
    const Slider* one = slider(setting);
    if (!one || !one->takes)
        return;
    if (held_ == setting)
        slider_released(setting);
    send_edit({setting, Edit::Action::reset, 0, 0, {}}, request_);
}
void Session::entered(Setting setting, const std::string& text) {
    const Slider* one = slider(setting);
    if (!one || !one->takes)
        return;
    // A text too long for a message is no number either, and part of it could
    // be another one: the plug-in refuses an empty text.
    send_edit({setting, Edit::Action::typed, 0, 0, text.size() > most_short ? std::string() : text},
              request_);
    entered_ = true;
}
void Session::chosen(Setting setting, std::uint32_t entry) {
    Menu* menu = setting == Setting::gain_mode ? &shown_.gain_mode
                 : setting == Setting::latency ? &shown_.latency
                                               : nullptr;
    if (!menu || entry >= menu->entries.size())
        return;
    menu->chosen = entry; // Until the plug-in says what it has, as for Bypass.
    send_edit({setting, Edit::Action::choose, 0, entry, {}}, request_);
}
void Session::ticked(Setting setting, bool on) {
    if (!is_box(setting))
        return;
    auto& box =
        setting == Setting::match_loudness ? shown_.match_loudness : shown_.report_filter_delay;
    box.ticked = on; // As for Bypass.
    send_edit({setting, on ? Edit::Action::tick : Edit::Action::untick, 0, 0, {}}, request_);
}
void Session::pressed(Press::What what) {
    if (what == Press::What::tick || what == Press::What::untick)
        shown_.speakers.ticked = what == Press::What::tick; // As for Bypass.
    send(socket_, Kind::press, request(request_, press({what, shown_.speakers.asks})),
         Wait::for_room);
}
void Session::send_act(const Act& act) {
    if (!act.act.empty())
        send(socket_, Kind::act, request(request_, window::act(act)), Wait::for_room);
}
void Session::play(std::size_t side) {
    const auto& c = shown_.compared;
    if (c.shown && side < c.sides.size() && !c.sides[side].plays && c.sides[side].enabled)
        send_act({c.sides[side].act, {}});
}
void Session::match_levels(bool on) {
    auto& box = shown_.compared.levels;
    box.ticked = on; // As for Bypass.
    send_act({on ? box.tick : box.untick, {}});
}
void Session::match_timing(bool on) {
    auto& box = shown_.compared.timing;
    box.ticked = on;
    send_act({on ? box.tick : box.untick, {}});
}
void Session::act(const FilterItem& item) {
    if (item.does == FilterItem::Does::act && item.enabled)
        send_act({item.act, {}});
}
// The buttons beside the message, or beside a name asked for: a question of
// the window's own, counted apart from the plug-in's, which count up from 0.
void Session::buttons() {
    shown_.naming = !naming_.empty();
    auto& s = shown_.speakers;
    s.yes = shown_.naming ? shown_.filter_menu.yes : yes_;
    s.no = shown_.naming ? shown_.filter_menu.no : no_;
    s.asks = shown_.naming ? ~named_ : asks_;
}
void Session::name(const FilterItem& item) {
    // (The menu may have been opened before the filters changed.)
    const auto& items = shown_.filter_menu.items;
    if (item.does != FilterItem::Does::name || !item.enabled ||
        std::none_of(items.begin(), items.end(), [&item](const FilterItem& one) {
            return one.does == item.does && one.act == item.act;
        }))
        return;
    // The plug-in's question is left for this one. A summary that still has
    // it may be on its way.
    if (!no_.empty() && naming_.empty()) {
        answered_ = asks_;
        send(socket_, Kind::press, request(request_, press({Press::What::no, asks_})),
             Wait::for_room);
    }
    naming_ = item.act;
    naming_request_ = request_;
    ++named_;
    no_.clear();
    buttons();
}
void Session::named(const std::optional<std::string>& text) {
    if (text)
        send_act({naming_, *text});
    naming_.clear();
    buttons();
}
void Session::missed(const std::string& why) {
    send(socket_, Kind::missed, why.substr(0, most_payload), Wait::for_room);
}
void Session::fail(const std::string& why) {
    send(socket_, Kind::failed, why.substr(0, most_payload), Wait::for_room);
}
} // namespace convolver::window
