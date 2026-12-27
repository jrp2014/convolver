// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112, VST3-13: the holder, the one thing the plug-in itself puts
// in the host's X11 window (the plan's "The holder"). It is a plain window
// that fills the host's, made at each opening of the view on an X11
// connection of that opening's own, and gone with it. The window program is
// started with the holder as the window to fill, so whatever the program
// does, ends or crashes, the host's window always holds one window of the
// plug-in's that stays: some hosts destroy theirs when the first window put
// into it goes (Ardour's toolkit does), and a host that only hides its
// plug-in window tells the plug-in nothing when it shows it again, which
// the X server says here.
//
// No toolkit, and no library that the plug-in's own names: the X11 client
// library (libxcb) is loaded when the first holder is made and not before,
// so a host that scans, loads or renders without a display, or on a machine
// without that library, never reaches it. XCB and not Xlib, whose error
// handler is one for the whole process and the host's to set: what fails
// here is seen on this connection alone.
//
// Every call is made on the host's UI thread. make() and the first note
// wait for the X server's answers, as the host's own toolkit does; nothing
// waits for another program.
#pragma once
#include <memory>
#include <string>

namespace convolver::window {
// Why libxcb cannot be used under the name `library`, for the log; empty
// when it can. What make() says of the real one ("libxcb.so.1"), which it
// loads once for the host's run.
std::string xcb_problem(const char* library);

// Whether this process is told of a display (DISPLAY), and what is said
// where it is not. Reads the environment only: nothing is connected to.
bool display_named() noexcept;
inline constexpr const char* no_display = "no X11 display: DISPLAY is not set";

class Holder {
  public:
    // Why no holder could be made.
    struct Problem {
        std::string why;
        // Evidence about the whole host process (no libxcb, no display
        // named), not about this opening (the host's window has gone, the
        // X server took no more clients).
        bool whole_host = false;
    };
    // The holder in the host's window `parent` (an X11 window ID), shown
    // and as large as `parent`. Nothing, with `problem`, when it cannot be
    // made.
    static std::unique_ptr<Holder> make(unsigned long parent, Problem& problem);
    // Closes the connection: the X server destroys the holder, and with it
    // whatever a window program still has in it.
    ~Holder();
    Holder(const Holder&) = delete;
    Holder& operator=(const Holder&) = delete;

    // The connection's descriptor, for the host's run loop: readable when
    // the X server has said something. look() must also be called from a
    // timer, as an answer waited for can bring events in with it, which
    // the descriptor then no longer shows.
    int descriptor() const noexcept;
    // The holder's X11 window ID, for the window program; 0 once the
    // host's window has gone and the holder with it.
    unsigned long window() const noexcept;

    // The host has hidden the window and has not shown it again.
    bool hidden() const noexcept;

    // Deals with what the X server has said, without waiting: keeps the
    // holder the size of the host's window, draws the note again where it
    // was covered, and says what the owner acts on.
    struct Seen {
        // A host hide, even if the window came back in the same turn.
        // Reparenting a mapped window also unmaps it briefly.
        bool closed = false;
        // The host has shown its window again: the host's window or one
        // above it was hidden while this holder was there, and every
        // window seen hidden has now been shown. The first showing of a
        // window that the host attached the view to before showing it is
        // not this.
        bool shown = false;
        // The host destroyed its window, and the holder with it.
        bool gone = false;
        // The connection has failed (the X server has gone): the
        // descriptor is to leave the run loop, and nothing more is seen.
        bool lost = false;
    };
    Seen look();

    // What the holder says while no window program fills it. Drawn in the
    // X server's own font, since there is no toolkit here: small, not
    // scaled with the desktop and not read by a screen reader.
    enum class Note {
        none,
        stopped, // The window has stopped; closing and reopening brings it back.
        cannot,  // No window can be shown in this host; use the host's controls.
    };
    void say(Note note);

  private:
    struct Connection;
    explicit Holder(std::unique_ptr<Connection> connection);
    std::unique_ptr<Connection> x_;
};
} // namespace convolver::window
