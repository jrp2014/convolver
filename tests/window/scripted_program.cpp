// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112: a window program without a window, for the tests of the
// plug-in's side (window_tests.cpp, tests/vst3/editor_linux_tests.cpp). It
// takes a real window program's arguments, then carries out the commands
// in the file CONVOLVER_WINDOW_SCRIPT names, one a line, and appends what
// it was started with and each message it receives to the file
// CONVOLVER_WINDOW_RECORD names, a line each, so a test can wait for a
// line. A summary is three lines: "summary ..." with the top line,
// "settings ..." with the playback settings and "speakers ..." with the
// speakers' rows. Commands:
//   hello [version]   say hello (this build's version, or another)
//   shown [W H]       say the window is shown and the size it needs (560 540)
//   closed            say the host closed its window
//   load PATH         ask for a filter file, under the request number of the
//                     last summary this program has read (0 before any)
//   beside PATH       ask for a filter file to compare with, the same way
//   act play 0|1, act levels|timing on|off, act item N [TEXT]
//                     what the user did to the filters compared, as the last
//                     summary offers it: a side's Play button, a box, or an
//                     item of the filter menu, with a name typed for it
//   keep              remember what the last summary offers
//   act-kept ...      as act, with what "keep" remembered
//   compared TEXT     read until the "compared" line holds this text
//   bypass 0|1        set Bypass, under that number
//   edit SETTING ACTION [VALUE]
//                     what the user did to a playback setting, under that
//                     number: SETTING is gain, gain_mode, mix or latency,
//                     ACTION is begin, move POSITION (millionths), end,
//                     reset, choose ENTRY or typed TEXT
//   press WHAT [N]    what the user pressed in the speakers' rows or beside
//                     the message, under that number: reset, tick, untick,
//                     yes or no, the last two as the answer to the
//                     question of the last summary, or to number N
//   gate NAME         wait until the test opens the gate (Scripted::open())
//   note TEXT         record "noted TEXT"
//   failed TEXT       say why no window can be shown
//   missed TEXT       say why the window could not be shown this time
//   raw HEX           send these bytes as one packet
//   expect KIND       read until a message of this kind has arrived
//   until TEXT        read until the newest summary's "settings" line holds
//                     this text (at once, if it does already)
//   sleep MS
//   exit STATUS       exit at once
//   die               end by a signal (SIGTERM), as a crash would
//   burst N           send N Bypass changes at once (on, off, on, ...)
//   leave             read until the plug-in closes the socket, then end
//                     at once with status 0
//   held [refused]    have another process attach to this one as a debugger
//                     does, and record "held PID" (that process's), or
//                     "not-held REASON" where the system does not allow it.
//                     "refused" simulates that refusal on any system.
//   ignore            stop reading and never exit
//   close             close the socket and never exit
// After the last command it reads until the plug-in closes the socket.
#include "messages.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <poll.h>
#include <sstream>
#include <string>
#include <sys/prctl.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {
using namespace convolver::window;

std::ofstream record;
int fd = -1;

void note(const std::string& line) {
    record << line << '\n' << std::flush;
}

const char* name(Kind kind) {
    switch (kind) {
    case Kind::hello:
        return "hello";
    case Kind::summary:
        return "summary";
    case Kind::shown:
        return "shown";
    case Kind::load:
        return "load";
    case Kind::set_bypass:
        return "set_bypass";
    case Kind::failed:
        return "failed";
    case Kind::closed:
        return "closed";
    case Kind::missed:
        return "missed";
    case Kind::edit:
        return "edit";
    case Kind::press:
        return "press";
    case Kind::act:
        return "act";
    case Kind::load_beside:
        return "load_beside";
    }
    return "unknown";
}

// The request number of the last summary read.
std::uint64_t latest = 0;
// The Speakers::asks of the last summary read.
std::uint32_t asks = 0;
// The "settings" line of the last summary read.
std::string settings_line;

// The comparison and the filter menu of the last summary read, the same as
// "keep" left them, and the comparison's line in the record.
struct Filters {
    Compared compared;
    FilterMenu menu;
};
Filters filters, kept;
std::string compared_line;

// "compared ✓ Playing A · one.wav (matched −1.6 dB)|Play B · two.wav
// (matched 0.0 dB) levels=1 timing=-", or "compared none"; and the menu's
// items, "!" before one that cannot be chosen: "menu Choose File…|…".
void describe(const Filters& f) {
    std::string line = "compared none", menu = "menu ";
    if (const auto& c = f.compared; c.shown) {
        const auto side = [](const ComparedSide& one) {
            return one.title + " (" + one.detail + ")" + (one.plays || one.enabled ? "" : "!");
        };
        const auto box = [](const ComparedBox& one) {
            return !one.shown ? "-" : one.ticked ? "1" : "0";
        };
        line = "compared " + side(c.sides[0]) + '|' + side(c.sides[1]) +
               " levels=" + box(c.levels) + " timing=" + box(c.timing);
    }
    // Appended piece by piece: GCC 12 warns wrongly of "|" + a temporary.
    for (const auto& item : f.menu.items) {
        if (menu.size() > 5)
            menu += '|';
        if (!item.enabled)
            menu += '!';
        menu += item.title;
    }
    if (line != compared_line)
        note(line);
    compared_line = line;
    note(menu);
}

// "play 1", "levels off", "timing on" or "item 3 New name", as an act.
std::optional<Act> act_of(const std::string& words, const Filters& f) {
    std::istringstream in(words);
    std::string what, which, text;
    in >> what >> which;
    std::getline(in >> std::ws, text);
    if (what == "levels" || what == "timing") {
        const auto& box = what == "levels" ? f.compared.levels : f.compared.timing;
        return Act{which == "on" ? box.tick : box.untick, {}};
    }
    const auto at = static_cast<std::size_t>(std::stoul(which));
    if (what == "play" && at < 2)
        return Act{f.compared.sides[at].act, {}};
    if (what == "item" && at < f.menu.items.size())
        return Act{f.menu.items[at].act, text};
    return std::nullopt;
}

// "summary Active|room.wav|Problem: ...|Still playing ...|FIX bypass=0 request=2".
void describe(const Message& message) {
    std::ostringstream line;
    line << name(message.kind);
    if (message.kind == Kind::hello) {
        const auto version = read_number(message.payload);
        line << ' ' << (version ? std::to_string(*version) : "unreadable");
    } else if (message.kind == Kind::summary) {
        if (const auto s = read_summary(message.payload)) {
            latest = s->request;
            line << ' ' << s->status << '|' << s->filter << '|' << s->headline << '|' << s->plays
                 << '|' << s->fix << " bypass=" << (s->bypass ? 1 : 0) << " request=" << s->request;
        } else {
            line << " unreadable";
        }
    }
    note(line.str());
    if (message.kind != Kind::summary)
        return;
    // "settings gain=-6@437500 mode=Manual mix=100@1000000 latency=Lowest
    // refused=0 said=0 notes=|| says=": a slider's box and position, with
    // "!" where it takes no changes; a menu's chosen entry; the two
    // counts; the notes, where there are any; and what a screen reader
    // was last to say. "reverb width=100@500000 match=0 delay=0 notes=||":
    // the same of Width and the two tick boxes.
    if (const auto s = read_summary(message.payload)) {
        const auto slider = [](const Slider& one) {
            return one.text + '@' + std::to_string(one.position) + (one.takes ? "" : "!");
        };
        const auto menu = [](const Menu& one) {
            return one.chosen < one.entries.size() ? one.entries[one.chosen] : std::string("none");
        };
        std::ostringstream settings;
        settings << "settings gain=" << slider(s->gain) << " mode=" << menu(s->gain_mode)
                 << " mix=" << slider(s->mix) << " latency=" << menu(s->latency)
                 << " refused=" << s->refused << " said=" << s->said_count
                 << " notes=" << s->gain_mode.note << '|' << s->mix.note << '|' << s->latency.note
                 << " says=" << s->said;
        settings_line = settings.str();
        note(settings_line);
        std::ostringstream reverb;
        reverb << "reverb width=" << slider(s->width) << " match=" << s->match_loudness.ticked
               << " delay=" << s->report_filter_delay.ticked << " notes=" << s->width.note << '|'
               << s->match_loudness.note << '|' << s->report_filter_delay.note;
        note(reverb.str());
        settings_line += '\n' + reverb.str();
        // "speakers Out 2: muted resets=1 ticked=0 yes=Reset no=Cancel
        // asks=1": the words, what can be reset, the box, the
        // buttons beside the message and their count.
        asks = s->speakers.asks;
        std::ostringstream speakers;
        speakers << "speakers " << s->speakers.text << " resets=" << s->speakers.resets
                 << " ticked=" << s->speakers.ticked << " yes=" << s->speakers.yes
                 << " no=" << s->speakers.no << " asks=" << asks;
        note(speakers.str());
        filters = {s->compared, s->filter_menu};
        describe(filters);
        // The description's place, where the comparison's note stands.
        note("description " + s->description);
    }
}

// "gain move 500000" as an edit: nothing for words that are not one.
std::optional<Edit> edit_of(const std::string& words) {
    std::istringstream in(words);
    std::string setting, action, value;
    in >> setting >> action;
    std::getline(in >> std::ws, value);
    Edit e;
    if (setting == "gain")
        e.setting = Setting::gain;
    else if (setting == "gain_mode")
        e.setting = Setting::gain_mode;
    else if (setting == "mix")
        e.setting = Setting::mix;
    else if (setting == "latency")
        e.setting = Setting::latency;
    else if (setting == "width")
        e.setting = Setting::width;
    else if (setting == "match_loudness")
        e.setting = Setting::match_loudness;
    else if (setting == "report_filter_delay")
        e.setting = Setting::report_filter_delay;
    else
        return std::nullopt;
    if (action == "begin") {
        e.action = Edit::Action::begin;
    } else if (action == "move") {
        e.action = Edit::Action::move;
        e.position = static_cast<std::uint32_t>(std::stoul(value));
    } else if (action == "tick") {
        e.action = Edit::Action::tick;
    } else if (action == "untick") {
        e.action = Edit::Action::untick;
    } else if (action == "end") {
        e.action = Edit::Action::end;
    } else if (action == "reset") {
        e.action = Edit::Action::reset;
    } else if (action == "choose") {
        e.action = Edit::Action::choose;
        e.entry = static_cast<std::uint32_t>(std::stoul(value));
    } else if (action == "typed") {
        e.action = Edit::Action::typed;
        e.text = value;
    } else {
        return std::nullopt;
    }
    return e;
}

// "yes 3" as a press: nothing for words that are not one.
std::optional<Press> press_of(const std::string& words) {
    std::istringstream in(words);
    std::string what;
    Press p;
    in >> what;
    if (!(in >> p.asks))
        p.asks = asks;
    using What = Press::What;
    if (what == "reset")
        p.what = What::reset;
    else if (what == "tick")
        p.what = What::tick;
    else if (what == "untick")
        p.what = What::untick;
    else if (what == "yes")
        p.what = What::yes;
    else if (what == "no")
        p.what = What::no;
    else
        return std::nullopt;
    return p;
}

// Reads one message, waiting for it; false when the plug-in has gone.
bool read_one(Message& message) {
    for (;;) {
        pollfd waiting{fd, POLLIN, 0};
        if (::poll(&waiting, 1, -1) < 0)
            continue;
        const Received got = receive(fd, message);
        if (got == Received::ended || got == Received::unreadable) {
            note("end");
            return false;
        }
        if (got == Received::message) {
            describe(message);
            return true;
        }
    }
}

std::string bytes_of(const std::string& hex) {
    std::string out;
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2)
        out.push_back(static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16)));
    return out;
}
} // namespace

int main(int argc, char** argv) {
    // Under its second name (convolver-window-second, a copy) the program
    // follows a script and keeps a record of its own, so that a test has
    // two window programs that do different things.
    const bool second = argc > 0 && std::string_view(argv[0]).ends_with("-second");
    const char* script_path =
        std::getenv(second ? "CONVOLVER_WINDOW_SCRIPT_SECOND" : "CONVOLVER_WINDOW_SCRIPT");
    const char* record_path =
        std::getenv(second ? "CONVOLVER_WINDOW_RECORD_SECOND" : "CONVOLVER_WINDOW_RECORD");
    if (!script_path || !record_path)
        return 64;
    // The descriptors this process was given, before it opens any, to show
    // that none of the host's reached it. The listing's own descriptor has
    // closed by the time each is checked.
    std::vector<int> listed, open;
    for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd"))
        listed.push_back(std::atoi(entry.path().filename().c_str()));
    for (const int number : listed)
        if (::fcntl(number, F_GETFD) != -1)
            open.push_back(number);
    std::sort(open.begin(), open.end());
    record.open(record_path, std::ios::app);
    std::string started = "start";
    for (int i = 1; i < argc; ++i) {
        started += ' ';
        started += argv[i];
        if (std::string(argv[i]) == "--socket" && i + 1 < argc)
            fd = std::atoi(argv[i + 1]);
    }
    started += " open:";
    for (const int number : open)
        started += ' ' + std::to_string(number);
    note(started);
    if (fd < 0)
        return 64;

    std::ifstream script(script_path);
    std::string line;
    Message message;
    while (std::getline(script, line)) {
        std::istringstream words(line);
        std::string command, rest;
        words >> command;
        std::getline(words >> std::ws, rest);
        if (command == "hello") {
            const auto version =
                rest.empty() ? protocol_version : static_cast<std::uint32_t>(std::stoul(rest));
            send(fd, Kind::hello, number(version), Wait::for_room);
        } else if (command == "shown") {
            Size needs{560, 620};
            if (!rest.empty())
                std::istringstream(rest) >> needs.width >> needs.height;
            send(fd, Kind::shown, size(needs), Wait::for_room);
        } else if (command == "closed") {
            send(fd, Kind::closed, {}, Wait::for_room);
        } else if (command == "load") {
            send(fd, Kind::load, request(latest, rest), Wait::for_room);
        } else if (command == "bypass") {
            send(fd, Kind::set_bypass, request(latest, flag(rest == "1")), Wait::for_room);
        } else if (command == "edit") {
            if (const auto e = edit_of(rest))
                send(fd, Kind::edit, request(latest, edit(*e)), Wait::for_room);
            else
                note("not an edit: " + rest);
        } else if (command == "press") {
            if (const auto p = press_of(rest))
                send(fd, Kind::press, request(latest, press(*p)), Wait::for_room);
            else
                note("not a press: " + rest);
        } else if (command == "beside") {
            send(fd, Kind::load_beside, request(latest, rest), Wait::for_room);
        } else if (command == "keep") {
            kept = filters;
        } else if (command == "act" || command == "act-kept") {
            if (const auto a = act_of(rest, command == "act" ? filters : kept))
                send(fd, Kind::act, request(latest, act(*a)), Wait::for_room);
            else
                note("not an act: " + rest);
        } else if (command == "compared") {
            while (compared_line.find(rest) == std::string::npos)
                if (!read_one(message))
                    return 0;
        } else if (command == "gate") {
            // Until the test opens it, or the plug-in has gone.
            const auto gate = std::filesystem::path(record_path).parent_path() / rest;
            while (!std::filesystem::exists(gate)) {
                pollfd other{fd, 0, 0};
                if (::poll(&other, 1, 2) > 0 && (other.revents & (POLLHUP | POLLERR)))
                    return 0;
            }
        } else if (command == "note") {
            note("noted " + rest);
        } else if (command == "environment") {
            // What this process was given under that name.
            const char* value = std::getenv(rest.c_str());
            note("environment " + rest + (value ? "=" + std::string(value) : " is not set"));
        } else if (command == "failed") {
            send(fd, Kind::failed, rest, Wait::for_room);
        } else if (command == "missed") {
            send(fd, Kind::missed, rest, Wait::for_room);
        } else if (command == "raw") {
            const std::string bytes = bytes_of(rest);
            // A test's deliberate bad packet: whether it went is the test's to see.
            const ssize_t wrote = ::write(fd, bytes.data(), bytes.size());
            static_cast<void>(wrote);
        } else if (command == "expect") {
            do {
                if (!read_one(message))
                    return 0;
            } while (rest != name(message.kind));
        } else if (command == "until") {
            while (settings_line.find(rest) == std::string::npos)
                if (!read_one(message))
                    return 0;
        } else if (command == "sleep") {
            std::this_thread::sleep_for(std::chrono::milliseconds(std::stol(rest)));
        } else if (command == "exit") {
            note("exit " + rest);
            return std::atoi(rest.c_str());
        } else if (command == "die") {
            note("die");
            std::raise(SIGTERM);
        } else if (command == "burst") {
            const long count = std::stol(rest);
            for (long i = 0; i < count; ++i)
                send(fd, Kind::set_bypass, request(latest, flag(i % 2 == 0)), Wait::for_room);
            note("burst");
        } else if (command == "leave") {
            // As a window program does: read until the plug-in closes the
            // socket, then end at once (no leak check to wait for).
            note("leave");
            while (read_one(message)) {
            }
            std::_Exit(0);
        } else if (command == "held") {
            // Another process attaches to this one as a debugger does and
            // never lets go: once this program is killed, the plug-in cannot
            // collect it until that process has gone.
            ::prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY);
            std::array<int, 2> said{-1, -1};
            const pid_t self = ::getpid();
            pid_t holder = -1;
            int error = 0;
            if (::pipe2(said.data(), O_CLOEXEC) == 0 && (holder = ::fork()) == 0) {
                ::close(fd);
                ::close(said[0]);
                if (rest == "refused")
                    error = EPERM;
                else
                    error = ::ptrace(PTRACE_SEIZE, self, nullptr, nullptr) == 0 ? 0 : errno;
                // The reader takes anything but a whole answer as a failure.
                if (::write(said[1], &error, sizeof error) != sizeof error || error)
                    std::_Exit(1);
                ::close(said[1]);
                for (;;)
                    ::pause();
            }
            if (holder < 0)
                error = errno;
            if (said[1] >= 0)
                ::close(said[1]);
            if (holder > 0) {
                ssize_t got;
                do {
                    got = ::read(said[0], &error, sizeof error);
                } while (got < 0 && errno == EINTR);
                if (got != sizeof error) {
                    error = EPIPE;
                    ::kill(holder, SIGKILL);
                }
                // Only a successful attachment hands the PID to the test.
                if (error)
                    while (::waitpid(holder, nullptr, 0) < 0 && errno == EINTR) {
                    }
            }
            if (said[0] >= 0)
                ::close(said[0]);
            note(error == 0 ? "held " + std::to_string(holder)
                            : std::string("not-held ") + std::strerror(error));
        } else if (command == "close") {
            note("close");
            ::close(fd);
            for (;;)
                ::pause();
        } else if (command == "ignore") {
            note("ignore");
            for (;;)
                ::pause();
        }
    }
    while (read_one(message)) {
    }
    return 0;
}
