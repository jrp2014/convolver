// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112, VST3-13: the one place where a face's window goes into the
// window the plug-in gives it, for the faces whose toolkits make X11
// windows (Qt 6 and GTK 4). That window is the
// holder, which the plug-in keeps in the host's X11 window and keeps the
// host's size (holder.hpp): to a face it is "the host's window" below, its
// one source of size and lifetime. The trial behind the plan found
// that each toolkit's own embedding (Qt's foreign parent, GTK's plug) hides
// the controls from screen readers, while an ordinary window of the
// toolkit's, taken out of the window manager's care and given the host's
// window as its parent, keeps them listed: so that is what this does, in
// plain Xlib on the toolkit's own connection.
#pragma once
#include <optional>
#include <string>
#include <vector>

// Xlib's own names for its connection and for a window's number, declared
// here so that a face need not include Xlib's headers, whose macros (None,
// Bool, CursorShape) break the toolkits' own.
extern "C" {
struct _XDisplay; // NOLINT(bugprone-reserved-identifier): Xlib's name.
}

namespace convolver::window {
using XDisplay = ::_XDisplay;
using XWindow = unsigned long;
// Why no X11 display can be opened, for the plug-in's log, before a
// toolkit tries and ends the program in its own way; empty when one can.
std::string display_problem();
// Makes `own`, a realized top-level window of the toolkit's that is not yet
// shown, a child of `parent` at its top left, outside the window manager's
// care. False when `parent` is not there (any more).
bool place_in_host(XDisplay* display, XWindow own, XWindow parent);
// Gives `own` the keyboard. The window manager does not, as the window is
// not its to manage, and without it typing follows the pointer: called on
// each click in the window, with the click's own time from the X server
// (`time`, in its milliseconds). The server's "now" will not do: a dialog
// that the same click opens is given the keyboard by the window manager at
// the click's time, which the server refuses as older than "now", and the
// dialog would open without the keyboard.
void take_keyboard(XDisplay* display, XWindow own, unsigned long time);
// Who has the keyboard now, for a window that wants it back once its
// dialog has closed.
enum class Keyboard {
    // No window, or one that the program which made `host` (host_window())
    // made: where a window manager puts it when a dialog closes. The window
    // may take it.
    free,
    // A window of another program's, or one of the face's own: it stays.
    another,
    // A window that this process made on another connection than the
    // face's. The desktop's own file dialog is one: a toolkit shows it
    // through the desktop's library (GTK's, for Qt on GNOME), which has a
    // connection of its own, and it is still there for a moment after it
    // has answered. Ask again shortly: where the keyboard goes next is not
    // known yet.
    leaving,
};
// `own`: the face's window. `id_mask`: the part of a window's number that
// its own program chooses, the same for every program (the
// "resource-id-mask" the X server gives each connection when it opens,
// which Xlib does not pass on: a face reads it from its toolkit's
// connection). The rest of the number says which connection made the
// window. A window's process is the `_NET_WM_PID` of the top-level window
// it is in, read without the machine's name beside it: another machine's
// process, or another container's, with this one's number is taken for
// this one, which costs a few more looks and never the keyboard.
// What one call finds may be on its way to something else: as a dialog
// goes, the keyboard is briefly with no window or with the window
// manager's own. A face asks twice, a moment apart (KeyboardWait).
Keyboard keyboard_holder(XDisplay* display, XWindow host, XWindow own, unsigned long id_mask);
// A face's looks for the keyboard after its dialog has closed, and what it
// does after each: the face asks keyboard_holder() and does as found()
// says. No X11 in it, so that the rule is tested as it is
// (`keyboard-wait` in vst3.editor).
class KeyboardWait {
  public:
    // How long after the dialog closed the first look is, and how long
    // after a look that settled nothing the next is.
    static constexpr int apart = 100; // ms
    // A look is two, this far apart, and counts only when both find the
    // same: as a dialog goes, the keyboard is for a millisecond or three
    // with no window, with the window manager's own or with the dialog's
    // that is no longer there, before the window manager gives it to the
    // host.
    static constexpr int twice = 20; // ms
    // How many looks more it makes while the desktop's own dialog is still
    // on its way out (Keyboard::leaving): about two and a half seconds in
    // all.
    static constexpr int looks = 20;
    enum class Then {
        take,  // The keyboard is free: take_keyboard().
        leave, // The user went elsewhere, or it took too long: nothing more.
        look,  // Ask again `after` ms from now.
    };
    struct Next {
        Then then;
        int after; // ms; for Then::look.
    };
    // A second dialog can open and close before the first timer fires.
    // Retire the old wait even when the host closed this dialog during
    // a restore. Only a user closing it wants the keyboard back.
    void dialog_closed(bool closed_for_user, auto cancel, auto start) {
        cancel();
        if (!closed_for_user) {
            *this = {};
            start(apart);
        }
    }

    // `now`: what keyboard_holder() has just answered.
    constexpr Next found(Keyboard now) {
        if (!before_) {
            before_ = now;
            return {Then::look, twice};
        }
        const Keyboard before = *before_;
        before_.reset();
        if (now == before && now == Keyboard::free)
            return {Then::take, 0};
        if (now == before && now == Keyboard::another)
            return {Then::leave, 0};
        // The desktop's own dialog has answered and not gone yet, or was
        // going between the two: the window manager has not had its turn.
        if (more_ <= 0)
            return {Then::leave, 0};
        --more_;
        return {Then::look, apart};
    }

  private:
    std::optional<Keyboard> before_; // The first of a look's two.
    int more_ = looks;
};
// A click in the window gives it the keyboard (take_keyboard()), and a
// host may take the keyboard back a moment later. Seen in Carla 2.5.8,
// where Space after a click on Bypass went to Carla: a window manager
// that offers the host's window the keyboard at every click in it
// (Openbox does, with WM_TAKE_FOCUS) is answered by the host, which gives
// the keyboard to a window of its own, after this window took it. (The
// JUCE library, which Carla hosts VST3 plug-ins with, answers so as its
// source reads; a test host that answers so shows the same.)
// The click was in this window, so the keyboard comes back to it, once
// for each click. A face tells this of each click and of each time its
// window loses the keyboard (the X server's FocusOut), and when lost()
// gives a time it asks keyboard_holder() and, found free, takes the
// keyboard at that time: the click's own, for take_keyboard()'s reason.
// The host's answer to the window manager carries the same time, which
// the X server accepts from both; a host that takes the keyboard at a
// later time can still move it again (recover_click below).
class ClickKeyboard {
  public:
    // Check after activation. REAPER on GNOME moved the keyboard first to
    // the FX window, then to its proxy, within 20 ms of the press.
    static constexpr int settle = 60; // ms
    // And again this long after each look, for a host on a busy machine: on
    // one of GitHub's the test host moved it after the first look. Often
    // enough that Qt, which closes a menu's list 100 ms after its window
    // lost the keyboard, seldom has to. (A click on the host's own control
    // in that time can lose the keyboard to this window.)
    static constexpr int settle_again = 30; // ms
    // How long after a click a loss is taken for the host's answer to it.
    // Carla's came within 20 ms. After that the user has gone elsewhere.
    static constexpr long long within = 250; // ms
    // A busy host can still be on its top-level window at 180 ms and move
    // to its proxy just afterwards: the last look is due at 240 ms.
    static constexpr int looks = 7;
    // How long after the click a look may still act. Each timer starts
    // when the look before it ran, so their delays add up: the last look
    // came at about 250 ms, and at 286 ms on a busy machine.
    static constexpr long long looks_within = 300; // ms
    // `now`: a clock's milliseconds. `time`: the click's, from the X
    // server.
    constexpr void clicked(long long now, unsigned long time) {
        click_ = Click{now, time};
        taken(now);
    }
    // The keyboard was taken with no click, after the dialog closed: a
    // host may answer that as it answers a click, so the face looks again
    // as after one (recover_click below). Seen in REAPER 7.86
    // under Openbox, where the keyboard was with REAPER's main window
    // when the dialog had gone: as this window took it, REAPER moved it
    // to its window for the plug-in and then to that window's proxy.
    constexpr void taken(long long now) {
        pressed_ = now;
        looks_ = looks;
    }
    // In how many milliseconds to look next, after clicked(), taken() or a
    // look; none when the looks are over.
    constexpr std::optional<int> next_look() {
        if (looks_ == 0)
            return std::nullopt;
        return looks_-- == looks ? settle : settle_again;
    }
    constexpr bool recent(long long now) const {
        return pressed_ && now >= *pressed_ && now - *pressed_ <= looks_within;
    }
    constexpr std::optional<unsigned long> lost(long long now) {
        if (!click_)
            return std::nullopt;
        const Click click = *click_;
        click_.reset();
        if (now < click.at || now - click.at > within)
            return std::nullopt;
        return click.time;
    }

  private:
    struct Click {
        long long at;
        unsigned long time;
    };
    std::optional<Click> click_;
    std::optional<long long> pressed_;
    int looks_ = 0;
};
// After a click, or after the keyboard was taken when the dialog had
// closed, recover from a host that moved focus again with a newer
// timestamp. Only the keyboard proxy of this very host window qualifies.
void recover_click(XDisplay* display, XWindow parent, XWindow own, unsigned long id_mask);
// Gives `own`, placed in the host's window, the size the host gave. The
// window manager has no say, so the size is set on the window itself.
void resize_in_host(XDisplay* display, XWindow own, unsigned width, unsigned height);
// Tells the toolkit where on the screen `own` now is, as a window manager
// tells the windows it manages: with a ConfigureNotify event of its own
// making. X11 reports only the place inside the host's window (0, 0), so
// without this a toolkit that works in screen positions (Qt) puts tooltips
// and pop-ups, and the positions it gives screen readers and magnifiers, at
// the screen's top left. Called when the pointer enters the window and when
// the window gets the keyboard, as nothing tells it that the host's window
// has moved (see watch_place() for a toolkit that can read the X server's
// events itself).
void tell_place(XDisplay* display, XWindow own);
// The windows that `parent` is in, the nearest first and the screen's root
// left out: the host's own, and around them a window manager's frame when
// there is one. They change while the window is open: a window manager
// that starts or takes the host's window later puts a frame around it, and
// a host may move the window it gave into another of its windows.
std::vector<XWindow> windows_above(XDisplay* display, XWindow parent);
// Asks the X server to tell this program when `above`, one of
// windows_above(), is moved, resized or put into another window: the
// program then calls tell_place(), so that the toolkit knows where its
// window is without waiting for the pointer, and reads windows_above()
// again when one was put into another window. forget_place() takes the
// request back for a window that is no longer above.
void watch_place(XDisplay* display, XWindow above);
void forget_place(XDisplay* display, XWindow above);
// The host's window is the one source of this window's size and lifetime
// (the plan's "Who owns what"). area_of(): the size of `parent` now, in the
// screen's pixels; nothing when it is not there (any more). follow():
// asks the X server to tell this program when `parent` is resized
// (ConfigureNotify) or destroyed (DestroyNotify), so the program fills it
// whatever the host tells the plug-in, and ends with it.
struct Area {
    unsigned width = 0, height = 0;
};
std::optional<Area> area_of(XDisplay* display, XWindow parent);
void follow(XDisplay* display, XWindow parent);
// Says that the dialog window `dialog` belongs to `host` (host_window()).
void make_transient(XDisplay* display, XWindow dialog, XWindow host);
// The host's own top-level window above `parent`: what a dialog is
// transient for, so that the window manager keeps it in front of the host.
XWindow host_window(XDisplay* display, XWindow parent);
} // namespace convolver::window
