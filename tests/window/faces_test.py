#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""PLUG-112, VST3-13: one face of the Linux window program in a real X11 window.

Runs the small test host (tests/vst3/x11_host.cpp: the real VST3 view,
controller and processor, and a plain X11 window) under a virtual display of
its own, with a window manager, a session bus and the accessibility bus, and
uses the face as a person would: through the accessibility interface a
screen reader reads (AT-SPI), and with the pointer and the keyboard
(xdotool). One session, with its steps overlapping as a person's do: what
the window shows, Bypass, the playback settings (typed, dragged, reset,
chosen, and set by the host), the speakers' settings with the questions
before a reset and before unfiltered sound is allowed, two filters compared
(added, switched, matched, renamed, removed and put back), the file dialog and its owner, a refused file, a
cancelled dialog, a project restored while the dialog is open, keyboard
focus, a host that takes the keyboard back after each click, the host
resizing its window with and without telling the view, a
second instance in the same host whose program is killed while the first
goes on, the host closing its window first, reopening at once with another
size, reopening on a desktop whose scale has changed, the program ended
from outside, and the host killed with its window open. Before the host
starts, the face is told by a stand-in for the plug-in what the real one
cannot be made to say here (told()). With --scale it starts on a scaled
desktop. With --window-manager the window manager is GNOME's (Mutter before
version 50, which composes the screen and tells a toolkit when it has shown
a picture) or KDE's (KWin) in place of Openbox, whose screen is made to say
what Mutter's says (announce_frames()). With --dialog gtk3 the file dialog
is GTK's, which Qt shows in place of its own on a GNOME desktop (through its
GTK platform theme, qt6-gtk-platformtheme): the same journey, without the
one step whose order of events a dialog on a connection of its own cannot
be given. With --passed-over qt6 the plug-in tries the Qt 6 program first,
which is made unable to start as on a desktop without Qt, and the journey
is the GTK 4 program's, started in its place. With --screen-reader the Orca screen reader is at work in the
session, the journey waits for it as a listener does (listened()), and
Orca must have said the result of a load and the whole of a refused file's
problem; that one step is left out here too.

It keeps a picture of the window and the list a screen reader is offered in
--keep, for CI to upload.

Needs Xvfb, openbox (or the window manager asked for), xdotool, xwininfo, xprop and xev (x11-utils), xrdb
(x11-xserver-utils), dbus-daemon,
the AT-SPI bus launcher (at-spi2-core) and PyGObject with the Atspi
introspection data (python3-gi, gir1.2-atspi-2.0); import, identify and
convert (ImageMagick) for the pictures and what is drawn; orca for
--screen-reader.
"""

import argparse
import ctypes
import ctypes.util
import os
import re
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

LAUNCHERS = ('/usr/libexec/at-spi-bus-launcher', '/usr/lib/at-spi2-core/at-spi-bus-launcher')
WAIT = 20.0
# The window's least size at a desktop scale of 100%, as the programs and the plug-in have it.
LEAST = (560, 620)
# How long after its file dialog closes the window takes the keyboard back
# (KeyboardWait::apart in plugins/window/embed_x11.hpp), in seconds.
KEYBOARD_BACK = 0.1


# What a window manager lists when it tells windows that their pictures
# were shown (announce_frames()).
FRAMES_SHOWN = '_NET_WM_FRAME_DRAWN'


class Failure(Exception):  # noqa: N818
    pass


def require(condition, message):
    if not condition:
        raise Failure(message)


def wait_for(done, what, limit=WAIT):
    """Polls `done` until it returns something true, which it then returns.

    `what`: what was waited for, or a function that says it when the wait
    has failed, with what was there then.
    """
    end = time.monotonic() + limit
    while True:
        result = done()
        if result:
            return result
        if time.monotonic() > end:
            raise Failure(f'timed out waiting for {what() if callable(what) else what}')
        time.sleep(0.05)


def errors_of(log):
    """Where the errors go that are written beside a host's lines."""
    return Path(log).with_name(Path(log).stem + '-errors.txt')


class Host:
    """The test host, with the lines it writes."""

    def __init__(self, program, env, log):
        self.lines = []
        # Both closed in stop(). What the host and the window programs it
        # starts write as errors goes to a file of its own: in one file with
        # the host's lines, a toolkit's warning written at the same moment
        # as a line cut it in two, and the line was not found.
        self.out = Path(log).open('w+', encoding='utf-8')  # noqa: SIM115
        self.errors = errors_of(log).open('w', encoding='utf-8')
        self.process = subprocess.Popen(
            [program], env=env, stdin=subprocess.PIPE, stdout=self.out, stderr=self.errors, text=True
        )

    def read(self):
        self.out.flush()
        return Path(self.out.name).read_text(encoding='utf-8').splitlines()

    def count(self, prefix):
        return sum(line.startswith(prefix) for line in self.read())

    def complaints(self):
        """What GTK has written of a size it could not lay a widget out in, among the errors of the host and its
        window programs: "Trying to measure GtkGrid … for width of 258, but it needs at least 286" (GTK 4.22),
        "attempt to allocate GtkBox … with width -23"."""
        text = errors_of(self.out.name).read_text(encoding='utf-8', errors='replace')
        return [line for line in text.splitlines() if re.search(r'Trying to measure|attempt to allocate', line)]

    def say(self, command):
        self.process.stdin.write(command + '\n')
        self.process.stdin.flush()

    def stop(self):
        if self.process.poll() is None:
            try:
                self.say('quit')
                self.process.wait(timeout=10)
            except (OSError, subprocess.TimeoutExpired):
                self.process.kill()
                self.process.wait()
        self.out.close()
        self.errors.close()
        return self.process.returncode


class Instance:
    """One instance of the plug-in in the host: its commands and its lines."""

    def __init__(self, host, number=1):
        self.host = host
        self.to = '' if number == 1 else f'{number} '

    def last(self, prefix):
        found = [line for line in self.host.read() if line.startswith(self.to + prefix)]
        return found[-1][len(self.to) :] if found else ''

    def count(self, prefix):
        return sum(line.startswith(self.to + prefix) for line in self.host.read())

    def say(self, command):
        self.host.say(self.to + command)

    def done(self, command, answer):
        """Gives a command and waits for the line the host answers it with."""
        before = self.count(answer)
        self.say(command)
        wait_for(lambda: self.count(answer) > before, f'the host to answer "{command}"')

    def state(self, key):
        match = re.search(rf'\b{key}=(.*?)(?= \w+=|$)', self.last('state '))
        return match.group(1) if match else None

    def windows(self):
        """The newest window line: the host's top-level window and the plug-in's area."""
        words = self.last('window ').split()
        return (int(words[1]), int(words[2])) if len(words) >= 3 else None


def run(command, env, **more):
    return subprocess.run(command, env=env, capture_output=True, text=True, check=False, **more)


def run_bytes(command, env):
    """What a command writes, as bytes."""
    return subprocess.run(command, env=env, capture_output=True, check=False).stdout


def children_of(pid):
    found = []
    for status in Path('/proc').glob('[0-9]*/status'):
        try:
            text = status.read_text(encoding='utf-8')
        except OSError:
            continue
        match = re.search(r'^PPid:\s*(\d+)', text, re.MULTILINE)
        if match and int(match.group(1)) == pid:
            found.append(int(status.parent.name))
    return found


class Screen:
    """What AT-SPI offers a screen reader, for the programs on this display."""

    def __init__(self):
        import gi

        gi.require_version('Atspi', '2.0')
        from gi.repository import Atspi

        self.atspi = Atspi

    def applications(self):
        desktop = self.atspi.get_desktop(0)
        desktop.clear_cache()
        found = []
        for index in range(desktop.get_child_count()):
            try:
                application = desktop.get_child_at_index(index)
                if application is not None:
                    found.append(application)
            except Exception:  # noqa: BLE001, S112, PERF203
                continue  # An application that has just gone.
        return found

    def walk(self, node, depth=0):
        if node is None or depth > 30:
            return
        yield node, depth
        try:
            count = node.get_child_count()
        except Exception:  # noqa: BLE001
            return
        for index in range(count):
            try:
                child = node.get_child_at_index(index)
            except Exception:  # noqa: BLE001, S112
                continue
            yield from self.walk(child, depth + 1)

    def text(self, node):
        """A node's words: its name, or for a label without one, its text."""
        try:
            name = node.get_name() or ''
            if not name and node.get_text_iface() is not None:
                name = self.atspi.Text.get_text(node, 0, self.atspi.Text.get_character_count(node)) or ''
        except Exception:  # noqa: BLE001
            return ''
        else:
            return name

    def content(self, node):
        """All a node says: its text when it holds one (the window's details), else its name."""
        return self.typed(node) or self.text(node)

    def role(self, node):
        try:
            return node.get_role_name()
        except Exception:  # noqa: BLE001
            return ''

    def faces(self):
        """The applications that show Convolver's window: those with its Choose Filter button."""
        return [
            application
            for application in self.applications()
            if any(self.role(n) in BUTTONS and self.text(n) == CHOOSE for n, _ in self.walk(application))
        ]

    def find(self, application, roles, text=None, starts=None):
        """The first node of one of `roles` that says `text`, or something that starts with `starts`.

        A node says its name, and one that holds a text of several
        paragraphs (the window's details) says each of them.
        """
        for node, _ in self.walk(application):
            if self.role(node) not in roles:
                continue
            for words in (self.text(node), *self.typed(node).split('\n')):
                if (text is None or words == text) and (starts is None or words.startswith(starts)):
                    return node
        return None

    def named(self, application, roles, name):
        """The first node of one of `roles` whose name is `name`.

        By its name alone: GTK's nodes (the desktop's own file dialog) do
        not all have the text they say they have.
        """
        for node, _ in self.walk(application):
            try:
                if self.role(node) in roles and node.get_name() == name:
                    return node
            except Exception:  # noqa: BLE001, S112, PERF203
                continue
        return None

    def listing(self, application):
        lines = []
        for node, depth in self.walk(application):
            states = node.get_state_set()
            marks = [
                name
                for name, state in (
                    ('focusable', self.atspi.StateType.FOCUSABLE),
                    ('has the keyboard', self.atspi.StateType.FOCUSED),
                    ('checked', self.atspi.StateType.CHECKED),
                    ('takes changes', self.atspi.StateType.SENSITIVE),
                    ('takes text', self.atspi.StateType.EDITABLE),
                    ('showing', self.atspi.StateType.SHOWING),
                )
                if states.contains(state)
            ]
            lines.append(f'{"  " * depth}{self.role(node)}: "{self.text(node)}" [{", ".join(marks)}]')
            if self.role(node) == 'text' and self.typed(node):
                lines += [f'{"  " * (depth + 1)}| {line}' for line in self.typed(node).split('\n')]
        return '\n'.join(lines)

    def labels(self, node):
        """The names of the labels that a screen reader is told go with the node."""
        names = []
        try:
            for relation in node.get_relation_set():
                if relation.get_relation_type() == self.atspi.RelationType.LABELLED_BY:
                    names += [relation.get_target(index).get_name() for index in range(relation.get_n_targets())]
        except Exception:  # noqa: BLE001
            return []
        return names

    def enabled(self, node):
        """Whether a screen reader is told the control can be used (GTK says sensitive, Qt that and enabled)."""
        node.clear_cache()
        return node.get_state_set().contains(self.atspi.StateType.SENSITIVE)

    def editable(self, node):
        """Whether a screen reader is told the box takes text (Qt calls a box editable that is read-only too)."""
        node.clear_cache()
        states = node.get_state_set()
        return states.contains(self.atspi.StateType.EDITABLE) and not states.contains(self.atspi.StateType.READ_ONLY)

    def has_keyboard(self, node):
        node.clear_cache()
        return node.get_state_set().contains(self.atspi.StateType.FOCUSED)

    def shown(self, node, depth=0):
        """walk(), without what is inside a part that is not showing.

        Qt 6.10 says of the chosen entry of a menu that is closed that it
        has the keyboard, whichever control has it; the closed menu's list
        is not showing. The application itself is never said to be (GTK).
        """
        if node is None or depth > 30:
            return
        yield node, depth
        try:
            node.clear_cache()
            if depth and not node.get_state_set().contains(self.atspi.StateType.SHOWING):
                return
            count = node.get_child_count()
        except Exception:  # noqa: BLE001
            return
        for index in range(count):
            try:
                child = node.get_child_at_index(index)
            except Exception:  # noqa: BLE001, S112
                continue
            yield from self.shown(child, depth + 1)

    def says_showing(self, application):
        """Whether the application says which parts inside its windows are showing.

        GTK 4.6, which releases are built with, says it of a window and of
        nothing in it.
        """
        for node, depth in self.walk(application):
            if depth < 2:
                continue
            try:
                node.clear_cache()
                if node.get_state_set().contains(self.atspi.StateType.SHOWING):
                    return True
            except Exception:  # noqa: BLE001, S112
                continue
        return False

    def focused(self, application):
        """The control that has the keyboard, in any of the application's windows."""
        # Qt 6.2 goes on saying it of the entry a closed menu was left at,
        # so an entry is the answer only where nothing else is.
        entry = None
        for node, _ in self.shown(application) if self.says_showing(application) else self.walk(application):
            try:
                node.clear_cache()
                if node.get_state_set().contains(self.atspi.StateType.FOCUSED):
                    if self.role(node) != 'list item':
                        return node
                    entry = entry or node
            except Exception:  # noqa: BLE001, S112, PERF203
                continue
        return entry

    def focused_entry(self, application):
        """The text box that has the keyboard, in any of the application's windows."""
        for node, _ in self.walk(application):
            try:
                states = node.get_state_set()
                if (
                    states.contains(self.atspi.StateType.FOCUSED)
                    and states.contains(self.atspi.StateType.EDITABLE)
                    and node.get_text_iface() is not None
                ):
                    return node
            except Exception:  # noqa: BLE001, S112, PERF203
                continue
        return None

    def typed(self, node):
        try:
            node.clear_cache()
            return self.atspi.Text.get_text(node, 0, self.atspi.Text.get_character_count(node))
        except Exception:  # noqa: BLE001
            return ''

    def along(self, node):
        """How far along a slider is, as its own number (0 to 1000 in both window programs)."""
        try:
            node.clear_cache()
            return self.atspi.Value.get_current_value(node)
        except Exception:  # noqa: BLE001
            return None

    def put(self, node, words):
        """Puts `words` into a box for text in one piece, as a paste does."""
        try:
            done = self.atspi.EditableText.set_text_contents(node, words)
        except Exception as error:  # noqa: BLE001
            raise Failure(f'the box for text does not take a text from the accessibility interface: {error}') from None
        require(done, 'the box for text refused a text from the accessibility interface')

    def press(self, node):
        """Does the control's first action, as a screen reader's user would."""
        require(self.has_action(node), f'"{self.text(node)}" offers a screen reader no action')
        require(self.atspi.Action.do_action(node, 0), 'the control refused its action')

    def process(self, application):
        return application.get_process_id()

    def checked(self, node):
        node.clear_cache()
        return node.get_state_set().contains(self.atspi.StateType.CHECKED)

    def box(self, node, *, in_window=False):
        """Where the node says it is, on the screen or within its window: left, top, width, height."""
        node.clear_cache()
        box = node.get_extents(self.atspi.CoordType.WINDOW if in_window else self.atspi.CoordType.SCREEN)
        return box.x, box.y, box.width, box.height

    def has_action(self, node):
        return node.get_action_iface() is not None and node.get_n_actions() >= 1


CHOOSE = 'Choose Filter…'
BUTTONS = ('push button', 'button')
CHECKS = ('check box',)
MENU_BUTTONS = (*BUTTONS, 'button menu', 'toggle button', 'push button menu', 'combo box')
LABELS = ('label', 'static', 'text')
# The least that "<b>" adds to the width of a name as it is drawn, in the
# pixels of a screen at 100%: each of its three letters is wider than 4.
BRACKETS = 12
# How many times the journey closes the desktop's own file dialog and
# looks for the keyboard.
GTK_ROUNDS = 8
# Programs that draw a window manager's frames, by the name in WM_CLASS.
FRAMES = ('mutter-x11-frames',)
REOPEN = "Close and reopen the plug-in's window to start it again."
# How each window manager is started.
WINDOW_MANAGERS = {
    'openbox': ['openbox'],
    'mutter': ['mutter', '--x11', '--sm-disable'],
    'kwin': ['kwin_x11'],
}
# The screen every run has, in pixels.
SCREEN = (2560, 1600)

# Wayland sessions, which most desktops start today: the compositor brings
# an X server of its own (XWayland) for X11 programs, and is that server's
# window manager. Each is given a program to run in the session, which
# says which display the compositor made. No screen and no input devices
# are needed: the pointer and the keys are the X server's own (XTEST),
# which the compositor does not see, so a click raises no window there.
WAYLAND_SESSIONS = {
    'mutter-wayland': ['mutter', '--headless', '--wayland', '--virtual-monitor', f'{SCREEN[0]}x{SCREEN[1]}'],
    'kwin-wayland': [
        'kwin_wayland',
        '--virtual',
        '--xwayland',
        '--width',
        str(SCREEN[0]),
        '--height',
        str(SCREEN[1]),
        '--no-lockscreen',
        '--no-global-shortcuts',
    ],
}


def write_wav(path, *, loud=False):
    """A stereo 16-bit WAV at 48 kHz with an impulse on each channel, or with every sample at full scale."""
    frames, channels, rate = 64, 2, 48000
    data = bytearray(frames * channels * 2)
    data[0:2] = (16384).to_bytes(2, 'little')
    data[2:4] = (16384).to_bytes(2, 'little')
    if loud:
        data = bytearray((32767).to_bytes(2, 'little') * (frames * channels))
    header = b'RIFF' + (36 + len(data)).to_bytes(4, 'little') + b'WAVEfmt ' + (16).to_bytes(4, 'little')
    header += (1).to_bytes(2, 'little') + channels.to_bytes(2, 'little') + rate.to_bytes(4, 'little')
    header += (rate * channels * 2).to_bytes(4, 'little') + (channels * 2).to_bytes(2, 'little')
    header += (16).to_bytes(2, 'little') + b'data' + len(data).to_bytes(4, 'little')
    Path(path).write_bytes(header + data)


def first_words(program, env):
    """Starts a face with no host and returns what it sends before it ends: (kind, text) pairs.

    The kinds are plugins/window/messages.hpp's: hello 1, failed 19 (no
    window in this host at all), missed 21 (not this time).
    """
    ours, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
    with ours, theirs:
        process = subprocess.Popen(
            [program, '--parent', '1', '--socket', str(theirs.fileno())],
            env=env,
            pass_fds=(theirs.fileno(),),
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        theirs.close()
        ours.settimeout(WAIT)
        sent = []
        try:
            while packet := ours.recv(1 << 17):
                sent.append((int.from_bytes(packet[:4], 'little'), packet[4:].decode('utf-8', errors='replace')))
        except socket.timeout:  # A TimeoutError only since Python 3.10.
            process.kill()
            sent.append((0, 'the program neither ended nor closed its socket'))
        process.wait()
    return sent


def screen_reader(env, scratch):
    """Starts Orca with its speech going nowhere and what it says written to a file (spoken())."""
    home = Path(env['HOME'])
    settings = home / '.config' / 'speech-dispatcher'
    settings.mkdir(parents=True, exist_ok=True)
    # No sound device is needed: the speech is made and thrown away.
    (settings / 'speechd.conf').write_text('AudioOutputMethod "libao"\n', encoding='utf-8')
    (home / '.libao').write_text('default_driver=null\n', encoding='utf-8')
    said = scratch / 'orca.txt'
    env['CONVOLVER_TEST_SPOKEN'] = str(said)
    return subprocess.Popen(
        [sys.executable, shutil.which('orca'), '--debug-file', str(said)],
        env=env,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )


def spoken(env):
    """What Orca has said so far, a line each."""
    said = Path(env['CONVOLVER_TEST_SPOKEN'])
    if not said.exists():
        return []
    return re.findall(r"SPEECH OUTPUT: '(.*?)' \{", said.read_text(encoding='utf-8', errors='replace'))


def listened(env, limit=90.0):
    """Waits, as a listener does, until Orca has said what it had to say.

    Orca writes down each thing it is told of and what it does about it, so
    it has caught up when its record stops growing. A journey that does not
    wait gets ahead of it: after a file dialog closes Orca works for seconds
    through what the dialog's hundreds of parts told it as they went, more
    than 50 things wait, and it then drops some kinds of news unread.
    """
    said = Path(env['CONVOLVER_TEST_SPOKEN'])
    end = time.monotonic() + limit
    size, since = -1, time.monotonic()
    while time.monotonic() < end:
        now = said.stat().st_size if said.exists() else 0
        if now != size:
            size, since = now, time.monotonic()
        elif time.monotonic() - since >= 1.0:
            return
        time.sleep(0.1)
    raise Failure(f'the screen reader was still at work after {limit:.0f} seconds')


KEPT_OPEN = []  # Connections to the X server that stay open until the test ends (told()).


def xlib(env):
    """Xlib and a connection of the test's own to the X server."""
    x11 = ctypes.CDLL(ctypes.util.find_library('X11') or 'libX11.so.6')
    x11.XOpenDisplay.restype = ctypes.c_void_p
    for answers_a_number in (x11.XInternAtom, x11.XDefaultRootWindow, x11.XCreateSimpleWindow):
        answers_a_number.restype = ctypes.c_ulong
    display = ctypes.c_void_p(x11.XOpenDisplay(env['DISPLAY'].encode()))
    require(display.value, 'the test has no connection to the X server')
    return x11, display


def told(program, env, screen, scale):
    """A face told what to show by a stand-in for the plug-in, in a plain window of the test's.

    For what the real plug-in in the journey's host cannot be made to say.
    The plug-in says that Bypass changed (the host set it): the face shows
    it and does not send it back as the user's change. A file's name that
    is not UTF-8, which a name on Linux need not be, in the heading, a
    tooltip and a refusal: the face shows it with a mark in place of the
    byte, and stays (the GTK 4 face ended, at the name or as soon as a
    screen reader read it). The status's symbol is drawn for each status, in
    its colour, with the word there for a screen reader. And with the plug-in
    gone, the face ends.
    """

    def put(number, width=4):
        return int(number).to_bytes(width, 'little')

    def text(utf8):
        return put(len(utf8)) + utf8

    def summary(request, *, bypass=False, mark=1, tone=1, **texts):
        said = {
            'filter': b'room.wav',
            'description': b'2 in',
            'status': b'Active',
            'status_help': b'Plays.',
            'bypass_help': b'Plays.',
        }
        said.update(texts)
        payload = put(request, 8) + bytes([bypass, mark, tone])
        # plugins/window/messages.hpp's Summary, in its order.
        for part in (
            'filter',
            'description',
            'status',
            'status_help',
            'headline',
            'plays',
            'reason',
            'fix',
            'cause',
            'note',
            'bypass_help',
        ):
            payload += text(said.get(part, b''))
        # Its settings: three sliders (position in millionths, whether it
        # takes changes, eleven texts), two menus, two tick boxes (whether
        # ticked, four texts), then what to say, the
        # counts of things said and of entries refused, and the request
        # number the plug-in takes changes from.
        for name, unit, shown in ((b'Gain', b' dB', b'0.0'), (b'Mix', b'% wet', b'100'), (b'Width', b'%', b'100')):
            payload += put(500000) + bytes([1])
            for part in (name, unit, b'', b'', b'', shown, shown + unit, b'Drag.', b'Type.', b'', b''):
                payload += text(part)
        for name, entries in ((b'Gain mode', (b'Manual', b'Auto')), (b'Latency', (b'Zero', b'Low'))):
            payload += text(name) + text(b'Choose.') + text(b'') + text(b'')
            payload += put(len(entries)) + b''.join(text(entry) for entry in entries) + put(0)
        for name in (b'Match loudness', b"Report filter's delay"):
            payload += bytes([0]) + text(name) + text(b'') + text(b'') + text(b'')
        # The speakers' rows: whether there is something to reset, whether
        # the box is ticked, the count of questions, and ten texts.
        payload += bytes([1, 0]) + put(0)
        payload += text(b'Speakers') + text(said.get('speakers', b'')) + text(b'')
        for part in (b'Room for two lines', b'Reset', b'', b'Never', b'', b'', b''):
            payload += text(part)
        # Two filters compared (EDGE-4): whether they are, the question,
        # for each side whether it plays and can be played and five texts,
        # and two boxes: shown, enabled, ticked, and four texts.
        second = said.get('second', b'')
        payload += bytes([bool(second)]) + text(b'Which?')
        for plays, title in ((1, b'Playing A'), (0, b'Play B, ' + second)):
            payload += bytes([plays, 1 - plays]) + text(title) + text(b'') + text(title) + text(title) + text(b'act')
        for name in (b'Match levels', b'Match timing'):
            payload += bytes([1, 1, 0]) + text(name) + text(b'') + text(b'on') + text(b'off')
        # The filter menu: eight texts and an item.
        for part in (b'Filter menu', b'', b'Compare', b'Name:', second, b'', b'Rename', b'Cancel'):
            payload += text(part)
        payload += put(1) + bytes([0, 1, 0, 0]) + text(b'Remove ' + second) + text(b'') + text(b'act')
        payload += text(b'') + put(0) + put(0) + put(0, 8)
        return put(2) + payload

    x11, display = xlib(env)
    width = round(700 * scale)
    parent = x11.XCreateSimpleWindow(
        display,
        ctypes.c_ulong(x11.XDefaultRootWindow(display)),
        200,
        200,
        width,
        round(300 * scale),
        0,
        ctypes.c_ulong(0),
        ctypes.c_ulong(0),
    )
    x11.XMapWindow(display, ctypes.c_ulong(parent))
    x11.XFlush(display)
    ours, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
    process = None
    try:
        ours.send(put(1) + put(12))  # hello, and the messages' version.
        ours.send(summary(1))
        process = subprocess.Popen(
            [program, '--parent', str(parent), '--socket', str(theirs.fileno())],
            env=env,
            pass_fds=(theirs.fileno(),),
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        theirs.close()

        def sent(limit):
            """The kinds of the messages the face has sent, waited for `limit` seconds."""
            kinds = []
            ours.settimeout(limit)
            try:
                while packet := ours.recv(1 << 17):
                    kinds.append(int.from_bytes(packet[:4], 'little'))
            except socket.timeout:  # A TimeoutError only since Python 3.10.
                pass
            return kinds

        def alive(when):
            require(process.poll() is None, f'{when}, the face ended with status {process.returncode}')

        face = wait_for(
            lambda: process.poll() is not None or (screen.faces() or [None])[0],
            'the controls of a face told by a stand-in for the plug-in',
        )
        alive('told what to show by a stand-in for the plug-in')
        bypass = wait_for(lambda: screen.find(face, CHECKS, 'Bypass'), "the stand-in's face's Bypass")
        first = sent(0.5)
        require(first == [1, 16], f'the face sent messages of kinds {first} on opening, not hello and shown')
        for request, on in ((2, True), (3, False), (4, True)):
            ours.send(summary(request, bypass=on))
            wait_for(lambda on=on: screen.checked(bypass) == on, f'the face to show Bypass {"on" if on else "off"}')
        back = sent(0.5)
        require(not back, f"told Bypass by the plug-in, the face sent messages of kinds {back}: not the user's changes")

        def top_line():
            """What is drawn along the window's top, where the status is: a colour for each pixel."""
            size = f'{width}x{round(50 * scale)}+0+0'
            taken = run_bytes(['import', '-window', str(parent), '-crop', size, '+repage', '-depth', '8', 'rgb:-'], env)
            require(taken, "there is no picture of the stand-in's window: it is not on the screen")
            return [tuple(taken[at : at + 3]) for at in range(0, len(taken) - 2, 3)]

        # What stands out as a colour, and not as a shade of grey.
        hues = {
            'green': lambda r, g, b: g > r + 60 and g > b + 40,
            'red': lambda r, g, b: r > g + 100 and r > b + 90 and abs(g - b) < 40,
            'orange': lambda r, g, b: r > g + 60 and g > b + 25,
        }

        def coloured(line):
            return {name: sum(is_it(*pixel) for pixel in line) for name, is_it in hues.items()}

        def settled(before):
            """What is drawn once it is no longer `before` and has stopped changing."""
            found = top_line()
            time.sleep(0.2)
            return found if found != before and found == top_line() else None

        # More than half of a filled symbol's square is its colour (at its
        # edges and where it is cut out it is mixed with the background),
        # and less of one drawn in lines (the clock). Each is counted beyond
        # the colours of the same words with no symbol: text smoothed for an
        # LCD screen (Qt 6.10 on Ubuntu 26.04) has orange and blue edges.
        filled, lines = 60 * scale * scale, 24 * scale * scale
        picture, drawn = top_line(), []
        for number, (mark, tone, word, hue) in enumerate(
            (
                (1, 1, 'Active', 'green'),
                (3, 3, 'Mismatch', 'orange'),
                (2, 2, 'Load failed', 'red'),
                (4, 3, 'Silent', 'orange'),
                (3, 0, 'Status', ''),
                (5, 0, 'Status', ''),
                (6, 0, 'Status', ''),
            )
        ):
            named = word.encode()
            ours.send(summary(10 + 2 * number, bypass=True, mark=0, tone=0, status=named))
            wait_for(lambda word=word: screen.find(face, LABELS, word), f'the status "{word}" for a screen reader')
            picture = wait_for(lambda: settled(picture), f'"{word}" to be drawn with no symbol')  # noqa: B023
            words = coloured(picture)
            ours.send(summary(11 + 2 * number, bypass=True, mark=mark, tone=tone, status=named))
            picture = wait_for(lambda: settled(picture), f'"{word}" to be drawn with symbol {mark}')  # noqa: B023
            added = {name: count - words[name] for name, count in coloured(picture).items()}
            enough = lines if mark == 3 else filled
            # (An edge of orange on a light background can pass for red.)
            require(
                all((count >= enough) if name == hue else (count < filled / 4) for name, count in added.items()),
                f'the symbol of "{word}" is not in {hue or "no colour"}: it adds the pixels {added} to {words}',
            )
            require(picture not in drawn, f'symbol {mark} with "{word}" looks like an earlier one')
            drawn.append(picture)

        odd, shown = b'sal\xf3n.wav', 'sal\ufffdn.wav'
        ours.send(
            summary(
                30,
                filter=odd,
                status_help=b'Plays ' + odd,
                bypass_help=b'Plays the input, not ' + odd,
                headline=b'Problem: Could not load \xe2\x80\x9c' + odd + b'\xe2\x80\x9d.',
                reason=b'/tmp/' + odd + b': cannot read this file',
                speakers=b'Out 1, ' + odd + b': muted',
                second=odd,
            )
        )
        named = wait_for(
            lambda: process.poll() is not None or screen.find(face, LABELS, shown),
            lambda: f'a name that is not UTF-8 to be shown as "{shown}":\n{screen.listing(face)}',
        )
        alive('told a name that is not UTF-8')
        require(named.get_description() == shown, f'its tooltip is offered as "{named.get_description()}"')
        said = [
            line
            for node, _ in screen.walk(face)
            for line in (screen.text(node), *screen.typed(node).split('\n'), node.get_description() or '')
        ]
        for words in (
            f'Problem: Could not load \u201c{shown}\u201d.',
            f'/tmp/{shown}: cannot read this file',
            f'Plays {shown}',
            f'Plays the input, not {shown}',
            f'Out 1, {shown}: muted',
            f'Play B, {shown}',
        ):
            require(
                any(words in line for line in said),
                f'a screen reader is not offered "{words}":\n{screen.listing(face)}',
            )
        time.sleep(0.5)
        alive('after a screen reader read a name that is not UTF-8')

        ours.close()
        try:
            process.wait(timeout=WAIT)
        except subprocess.TimeoutExpired:
            raise Failure('with the plug-in gone, the face stayed') from None
        require(process.returncode == 0, f'with the plug-in gone, the face ended with status {process.returncode}')
        wait_for(lambda: not screen.faces(), "the stand-in's face to leave the accessibility list")
    finally:
        ours.close()
        theirs.close()  # Again does no harm.
        if process and process.poll() is None:
            process.kill()
            process.wait()
        # The window goes and the connection stays, for the rest of the
        # run. A window's number belongs to its connection, and the X
        # server gives a closed connection's numbers to the next program
        # that connects: the host's window got this window's number while
        # the window manager was still letting this one go, and the window
        # manager made it this one's size, 700 by 300, with half the
        # controls outside it.
        x11.XDestroyWindow(display, ctypes.c_ulong(parent))
        x11.XSync(display, 0)
        KEPT_OPEN.append((x11, display))


def announce_frames(env):
    """Makes the screen say that windows are told when their pictures are shown.

    A window manager that composes the screen says so in the list of what
    it supports (_NET_WM_FRAME_DRAWN: Mutter, on a GNOME desktop), and
    tells the windows it manages. GDK then draws a window's next picture
    only when told that the last one was shown, and a window that is put
    into the host's is never told: the GTK 4 window showed its first
    picture for good. Openbox says no such thing, so the name is added to
    its list here, which is all it takes to bring the wait about, on any
    machine.
    """

    def supported():
        said = run(['xprop', '-root', '_NET_SUPPORTED'], env).stdout
        return [name.strip() for name in said.split('=', 1)[1].split(',')] if '=' in said else None

    names = wait_for(supported, "the window manager's list of what it supports")
    if FRAMES_SHOWN not in names:
        # xprop sets one atom, not a list with one more: Xlib adds it.
        x11, display = xlib(env)
        try:
            atoms = [
                ctypes.c_ulong(x11.XInternAtom(display, name, 0)) for name in (b'_NET_SUPPORTED', FRAMES_SHOWN.encode())
            ]
            x11.XChangeProperty(
                display,
                ctypes.c_ulong(x11.XDefaultRootWindow(display)),
                atoms[0],
                ctypes.c_ulong(4),  # XA_ATOM
                32,
                2,  # PropModeAppend
                ctypes.byref(atoms[1]),
                1,
            )
        finally:
            x11.XCloseDisplay(display)
    wait_for(lambda: FRAMES_SHOWN in (supported() or []), f'the screen to say {FRAMES_SHOWN}')
    require(set(names) <= set(supported()), 'the rest of what the window manager supports was lost')


def window_manager_ready(env):
    """Waits until the window manager shows a window that asks to be shown.

    Openbox says what it supports before it reads its theme and fonts, and
    a window that asks in between stays hidden until something else happens
    on the screen. On a machine that has just started the fonts can take
    seconds: the window of the test's own in told() was then never shown,
    and nothing could be seen drawn in it. Each try is a new window, as the
    next one is what wakes Openbox.
    """
    x11, display = xlib(env)
    root = ctypes.c_ulong(x11.XDefaultRootWindow(display))

    def shows():
        tried = x11.XCreateSimpleWindow(display, root, 0, 0, 20, 20, 0, ctypes.c_ulong(0), ctypes.c_ulong(0))
        x11.XMapWindow(display, ctypes.c_ulong(tried))
        x11.XFlush(display)
        time.sleep(0.1)
        return 'IsViewable' in run(['xwininfo', '-id', str(tried)], env).stdout

    try:
        wait_for(shows, 'the window manager to show a window')
    finally:
        x11.XCloseDisplay(display)  # Its windows go with it.


def geometry(env, window):
    """A window's size, and its children's, as the X server has them."""
    out = run(['xwininfo', '-id', str(window), '-children'], env).stdout
    own = re.search(r'Width: (\d+)\s+Height: (\d+)', run(['xwininfo', '-id', str(window)], env).stdout)
    children = re.findall(r'^\s+(0x[0-9a-f]+) .*?(\d+)x(\d+)\+(-?\d+)\+(-?\d+)', out, re.MULTILINE)
    return (int(own.group(1)), int(own.group(2))) if own else None, [
        (int(c[0], 16), int(c[1]), int(c[2]), int(c[3]), int(c[4])) for c in children
    ]


def root_children(env):
    """The windows directly on the screen that are shown: number and place."""
    out = run(['xwininfo', '-root', '-children'], env).stdout
    found = {}
    for number in re.findall(r'^\s+(0x[0-9a-f]+) ', out, re.MULTILINE):
        # A toolkit may keep a window it has taken off the screen (GTK keeps
        # its tooltip's), so each is asked whether it is shown, and the same
        # answer gives its place. The place in the list above is older than
        # that answer: GTK 4.6 makes its tooltip's window 100 by 100 at the
        # screen's corner and moves it just before showing it, and a place
        # from the list beside a later "shown" was the corner's.
        own = run(['xwininfo', '-id', number], env).stdout
        if 'Map State: IsViewable' not in own:
            continue
        place = [
            re.search(rf'^\s+{name}:\s+(-?\d+)$', own, re.MULTILINE)
            for name in ('Absolute upper-left X', 'Absolute upper-left Y', 'Width', 'Height')
        ]
        if not all(place):
            continue  # it went while it was being asked
        x, y, width, height = (int(part.group(1)) for part in place)
        if width > 8 and height > 8:
            found[int(number, 16)] = (x, y, width, height)
    return found


def text_resolution(env, scale):
    """Sets the text's size for the programs that start from now on, as a desktop does: 96 dots to the inch is 100%."""
    subprocess.run(
        ['xrdb', '-nocpp', '-merge'], env=env, input=f'Xft.dpi: {round(96 * scale)}\n', text=True, check=True
    )


def kept_name(args):
    """What this run's files in --keep are called."""
    return (
        f'{args.face}-scale-{args.scale:g}'
        + ('' if args.dialog == 'qt' else f'-{args.dialog}-dialog')
        + ('' if args.window_manager == 'openbox' else f'-{args.window_manager}')
        + (f'-after-{args.passed_over}' if args.passed_over else '')
        + ('-screen-reader' if args.screen_reader else '')
    )


def check(args, env, scratch, notes, host_libraries):
    screen = Screen()
    scale = args.scale
    own_dialog = args.dialog != 'qt'  # The desktop's own file dialog, not Qt's.
    gtk_dialog = own_dialog or args.face == 'gtk4'  # GTK's file dialog, whoever shows it.
    # GTK scales its windows by whole numbers only, and enlarges its text by the rest.
    whole = max(1, int(scale))
    kept_as = kept_name(args)
    least = (round(LEAST[0] * scale), round(LEAST[1] * scale))
    good, bad, third = scratch / 'room.wav', scratch / 'notes.wav', scratch / 'hall.wav'
    write_wav(good)
    write_wav(third)
    bad.write_text('not a sound file', encoding='utf-8')
    log = scratch / 'convolver.log'
    env = dict(env, CONVOLVER_LOG=str(log), CONVOLVER_WINDOW_FACE=args.face)

    def xdo(*words):
        result = run(['xdotool', *words], env)
        require(result.returncode == 0, f'xdotool {" ".join(words)}: {result.stderr.strip()}')
        return result.stdout.strip()

    def shown(name, *, program=False):
        """The windows shown whose title holds `name`; xdotool fails when there are none.

        With `program`, only a program's own windows: a window manager that
        draws its frames from a program of its own (Mutter does) gives each
        frame its window's title.
        """
        # A window that goes while xdotool lists them ends xdotool with an
        # X error and no list at all, which is not "none shown": list again.
        for _ in range(40):
            listed = run(['xdotool', 'search', '--onlyvisible', '--name', name], env)
            if not listed.stderr.strip():
                break
            time.sleep(0.05)
        else:
            raise Failure(f'xdotool could not list the windows shown: {listed.stderr.strip()}')
        found = set(listed.stdout.split())
        if program:
            found = {
                window
                for window in found
                if not any(f'"{frames}"' in run(['xprop', '-id', window, 'WM_CLASS'], env).stdout for frames in FRAMES)
            }
        return found

    def described(window):
        """What a window is, for a failure's message, now and half a second on.

        Its title, size, whether it is shown, its class and its owner.
        """

        def now():
            facts = [
                line.strip()
                for line in run(['xwininfo', '-id', str(window)], env).stdout.splitlines()
                if any(word in line for word in ('xwininfo:', 'Width:', 'Height:', 'Map State:'))
            ]
            facts += [
                line.strip()
                for line in run(
                    ['xprop', '-id', str(window), 'WM_CLASS', 'WM_TRANSIENT_FOR', '_NET_WM_STATE'], env
                ).stdout.splitlines()
                if line.strip()
            ]
            return '; '.join(facts) or 'no such window'

        first = now()
        time.sleep(0.5)
        return f'{first} | half a second later: {now()}'

    def logged(text):
        return log.exists() and text in log.read_text(encoding='utf-8', errors='replace')

    def place_of(window):
        found = re.search(
            r'Absolute upper-left X:\s*(-?\d+)\s+Absolute upper-left Y:\s*(-?\d+)',
            run(['xwininfo', '-id', str(window)], env).stdout,
        )
        return int(found.group(1)), int(found.group(2))

    def managed(top):
        """Waits until the window manager has taken a host's new window.

        It puts the window in a frame of its own and gives it a place: until
        then the window's place can still change, and the frame is one more
        window on the screen that was not there before.
        """

        def said():
            found = run(['xprop', '-id', str(top), 'WM_NAME', 'WM_STATE'], env)
            return f'the window manager to take the window {top}: xprop says ' + ' '.join(
                (found.stdout + found.stderr).split()
            )

        wait_for(lambda: 'window state: Normal' in run(['xprop', '-id', str(top), 'WM_STATE'], env).stdout, said)

    def user_moves(top, x, y):
        """The user moves a host's window: answers once it stays there.

        The window manager may still be giving a new window its first place
        after it has said that the window is shown (Mutter in a Wayland
        session does), and `xdotool windowmove --sync` waits for any move,
        that one too. A pointer aimed then is beside the control a moment
        later: this window's tooltip was waited for in vain.
        """
        xdo('windowmove', str(top), str(x), str(y))
        seen, since = place_of(top), time.monotonic()

        def stays():
            nonlocal seen, since
            now = place_of(top)
            if now != seen:
                seen, since = now, time.monotonic()
            # The place asked for is the frame's, and this the window's in it.
            there = 0 <= now[0] - x <= 100 and 0 <= now[1] - y <= 100
            return there and time.monotonic() - since > 0.3

        wait_for(stays, lambda: f"the host's window to stay at {x}, {y}, where it was moved: it is at {place_of(top)}")

    def fills(area):
        """The size of the plug-in's area, once it holds one window (the
        holder) that fills it, and that one the face's window, filling it."""
        size, inside = geometry(env, area)
        if not size or len(inside) != 1 or inside[0][1:3] != size or inside[0][3:5] != (0, 0):
            return None
        within = geometry(env, inside[0][0])[1]
        return len(within) == 1 and within[0][1:3] == size and within[0][3:5] == (0, 0) and size

    def on_screen(box):
        """Where to take a picture of a box on the screen: a window, and the box's place in it.

        The screen itself on an X server. In a Wayland session the X
        server's screen holds no picture (the compositor draws each window
        for itself), so the picture is taken from the window on the screen
        that the box is in.
        """
        left, top, width, height = box
        if 'WAYLAND_DISPLAY' not in env:
            return 'root', left, top
        centre = (left + width // 2, top + height // 2)
        around = [
            (w * h, number, x, y)
            for number, (x, y, w, h) in root_children(env).items()
            if x <= centre[0] < x + w and y <= centre[1] < y + h
        ]
        if not around:
            return 'root', left, top
        _, number, x, y = min(around)
        return str(number), left - x, top - y

    def colours(window):
        """How many colours a window shows: one when nothing is drawn in it."""
        picture = subprocess.run(['import', '-window', str(window), 'png:-'], env=env, capture_output=True, check=False)
        counted = subprocess.run(
            ['identify', '-format', '%k', 'png:-'], env=env, input=picture.stdout, capture_output=True, check=False
        )
        return int(counted.stdout or 0)

    def drawn_width(box):
        """How wide what is drawn in a control's box is, in pixels: the box without the plain edges around it.

        `box` is where the control is on the screen, in pixels.
        """
        left, top, width, height = box
        if width <= 0 or height <= 0:
            return 0
        window, left, top = on_screen(box)
        picture = subprocess.run(
            ['import', '-window', window, '-crop', f'{width}x{height}+{left}+{top}', '+repage', 'png:-'],
            env=env,
            capture_output=True,
            check=False,
        )
        trimmed = subprocess.run(
            ['convert', 'png:-', '-trim', '-format', '%w %k', 'info:-'],
            env=env,
            input=picture.stdout,
            capture_output=True,
            check=False,
        )
        found = trimmed.stdout.split()
        # One colour: nothing is drawn there, and trimming leaves the whole box.
        return int(found[0]) if len(found) == 2 and int(found[1]) > 1 else 0

    def drawn_from(box):
        """How far from a box's left edge what is drawn in it starts, in pixels; None where nothing is drawn.

        `box` is where the box is on the screen, in pixels.
        """
        left, top, width, height = box
        if width <= 0 or height <= 0:
            return None
        window, left, top = on_screen(box)
        picture = subprocess.run(
            ['import', '-window', window, '-crop', f'{width}x{height}+{left}+{top}', '+repage', 'png:-'],
            env=env,
            capture_output=True,
            check=False,
        )
        # The smallest box that holds what differs from the corners' colour: WxH+X+Y.
        trimmed = subprocess.run(
            ['convert', 'png:-', '-format', '%@ %k', 'info:-'],
            env=env,
            input=picture.stdout,
            capture_output=True,
            text=False,
            check=False,
        )
        found = trimmed.stdout.decode(errors='replace').split()
        if len(found) != 2 or int(found[1]) <= 1:
            return None
        return int(found[0].split('+')[1])

    def settled(read, what):
        """What `read` gives once it gives the same twice, a moment apart, and not nothing.

        A picture taken as a control's words change may still show the
        words from before: a window manager that composes the screen
        (Mutter) shows a change a frame or two later.
        """
        last = [None]

        def same():
            now = read()
            agreed = now and now == last[0]
            last[0] = now
            if not agreed:
                time.sleep(0.15)
            return agreed and now

        return wait_for(same, what)

    def picture(box):
        """What is drawn in a box on the screen, as the user sees it: a number for the picture."""
        left, top, width, height = box
        window, left, top = on_screen(box)
        taken = subprocess.run(
            ['import', '-window', window, '-crop', f'{width}x{height}+{left}+{top}', '+repage', 'rgb:-'],
            env=env,
            capture_output=True,
            check=False,
        )
        return hash(taken.stdout) if taken.stdout else None

    def holder_alone(area):
        """The holder is in the plug-in's area, with nothing in it."""
        inside = geometry(env, area)[1]
        return len(inside) == 1 and geometry(env, inside[0][0])[1] == []

    def face_of(process):
        return next((face for face in screen.faces() if screen.process(face) == process), None)

    def programs():
        return sorted(children_of(host.process.pid))

    # A display that is named and cannot be reached (an X server with no
    # place free for one more client, for one) is this opening's fault,
    # which the next opening may not meet: the face says "missed". With no
    # display named at all it says "failed", which stops the window being
    # offered in this host's run. (It said "failed" for both.)
    program = str(Path(args.host).parent / f'convolver-window-{args.face}')
    alone = {key: value for key, value in env.items() if key != 'DISPLAY'}
    said = first_words(program, dict(alone, DISPLAY=':convolver-no-such-display'))
    require(
        [kind for kind, _ in said] == [1, 21]
        and 'cannot open the X11 display ":convolver-no-such-display"' in said[1][1],
        f'with a display it cannot reach, the face sent {said}',
    )
    said = first_words(program, alone)
    require(
        [kind for kind, _ in said] == [1, 19] and 'DISPLAY is not set' in said[1][1],
        f'with no display named, the face sent {said}',
    )
    told(program, env, screen, scale)

    host_program = args.host
    if args.passed_over:
        # The plug-in's first window program cannot start here, as on a
        # desktop without its toolkit: the host and both programs in a
        # folder of their own, where Qt is told that its plug-ins (the one
        # for X11 displays among them) are in a folder that is not there.
        # The plug-in is to start this run's face in its place.
        folder = scratch / 'programs'
        folder.mkdir()
        for name in (Path(args.host).name, f'convolver-window-{args.passed_over}', f'convolver-window-{args.face}'):
            shutil.copy2(Path(args.host).parent / name, folder / name)
        (folder / 'qt.conf').write_text('[Paths]\nPlugins=/nonexistent\n', encoding='utf-8')
        host_program = str(folder / Path(args.host).name)
        env = dict(env, CONVOLVER_WINDOW_FACE=f'{args.passed_over},{args.face}')
    host = Host(host_program, dict(env, LD_LIBRARY_PATH=host_libraries), scratch / 'host.txt')
    one, two = Instance(host), Instance(host, 2)
    killed = False
    try:
        # The window opens with what plays.
        wait_for(one.windows, 'the host to attach the view')
        require('refused' not in one.last('window '), 'the view refused the host window')
        face = wait_for(lambda: (screen.faces() or [None])[0], "the face's controls in the accessibility list")
        if args.passed_over:
            require(
                logged('Qt could not start')
                and logged(f'convolver-window-{args.face} is started in its place.')
                and not logged('cannot be shown'),
                'the log does not say that one window program was started in the place of another:\n'
                + (log.read_text(encoding='utf-8', errors='replace') if log.exists() else 'no log'),
            )
            notes.append(
                f'The {args.passed_over} program could not start here, and the plug-in started the {args.face} '
                'program in its place.'
            )
        top, area = one.windows()
        managed(top)
        bypass = screen.find(face, CHECKS, 'Bypass')
        require(bypass is not None, 'no check box named Bypass')
        require(not screen.checked(bypass), 'Bypass opened checked')
        for words in ('No filter loaded', 'No filter', 'Audio passes unchanged.'):
            require(screen.find(face, LABELS, words) is not None, f'no text "{words}" for a screen reader')
        notes.append('Offered to a screen reader on opening:\n' + screen.listing(face))

        # The face fills the plug-in's area, at the size its controls need
        # at this scale, which the view asked the host for.
        size = wait_for(
            lambda: fills(area),
            lambda: (
                f"the face's window to fill the plug-in's area: the area is {geometry(env, area)}, and in its "
                f'first window is {[geometry(env, inside[0]) for inside in geometry(env, area)[1][:1]]} '
                '(each a size and the windows inside: number, width, height, x, y)'
            ),
        )
        require(size[0] >= least[0] and size[1] >= least[1], f'the window is {size}, under {least} at scale {scale:g}')
        if args.face == 'gtk4':
            # GDK sets the place it keeps for its window again when it
            # resizes the window itself, and that place is not in the
            # host's window (GTK 4.22: the window opened far outside what
            # the host shows). Moved in the host's window, the face's
            # window comes back to fill it.
            (moved,) = geometry(env, geometry(env, area)[1][0][0])[1]
            xdo('windowmove', str(moved[0]), '40', '30')
            wait_for(
                lambda: fills(area),
                lambda: (
                    "the face's window to come back to the host's top left: in the holder is "
                    f'{geometry(env, geometry(env, area)[1][0][0])[1]} (number, width, height, x, y)'
                ),
            )
        require(
            one.count('asked ') == (0 if size == LEAST else 1),
            'the view did not ask the host once, and only for a larger opening size',
        )
        notes.append(f'Opening size at scale {scale:g}: {size[0]} x {size[1]} pixels.')
        # Which font a toolkit draws with decides what a renderer's fault
        # looks like: one showed with a desktop's font and not with CI's.
        if shutil.which('fc-match'):
            font = subprocess.run(['fc-match', 'sans'], env=env, capture_output=True, text=True, check=False)
            notes.append('The font for "sans" on this machine: ' + (font.stdout.strip() or 'not said') + '.')

        # Where the window is on the screen, and where the face tells a
        # screen reader or a magnifier that Bypass is.
        left, upper = place_of(area)
        said = screen.box(bypass)
        require(said[2] > 0 and said[3] > 0, 'Bypass has no size for a screen reader')

        def within(box, x0, y0):
            return x0 <= box[0] and box[0] + box[2] <= x0 + size[0] and y0 <= box[1] and box[1] + box[3] <= y0 + size[1]

        scaled = tuple(round(n * scale) for n in said)
        # A toolkit that says only where a control is within its window
        # (GTK 4): the place of the window is added here, as a screen reader
        # or a magnifier would have to and cannot.
        in_window = not (within(said, left, upper) or within(scaled, left, upper))
        if in_window:
            inside = tuple(n * whole for n in screen.box(bypass, in_window=True))
            require(
                args.face == 'gtk4' and within(inside, 0, 0),
                f'Bypass is said to be at {said} on the screen and {inside} in its window, which is at {left}, {upper}',
            )
            units = whole
            notes.append(
                'Positions offered to a screen reader or magnifier: within the window only. On the screen, '
                f'Bypass is said to be at {said[0]}, {said[1]}; it is at {left + inside[0]}, {upper + inside[1]}.'
            )
        else:
            units = 1 if within(said, left, upper) else scale
            notes.append(
                'Positions offered to a screen reader or magnifier: on the screen, in '
                + ("the screen's pixels." if units == 1 else f"the toolkit's units of {units:g} pixels.")
            )

        def window_place(node):
            """Where on the screen the window of a face's control is: the place of the plug-in's area it fills."""
            process = node.get_process_id()
            for instance in (one, two):
                found = instance.windows()
                if not found:
                    continue
                for holder in geometry(env, found[1])[1]:
                    for own in geometry(env, holder[0])[1]:
                        if f'= {process}\n' in run(['xprop', '-id', str(own[0]), '_NET_WM_PID'], env).stdout:
                            return place_of(found[1])
            raise Failure(f"no window of process {process} in a plug-in's area")

        def pixels(node, by=None):
            """Where a control is on the screen, in pixels: left, top, width, height."""
            by = units if by is None else by
            if not in_window:
                return tuple(round(n * by) for n in screen.box(node))
            box = tuple(round(n * by) for n in screen.box(node, in_window=True))
            left, upper = window_place(node)
            return left + box[0], upper + box[1], box[2], box[3]

        def centre(node, by=None):
            """The middle of a control on the screen, in pixels, for the pointer."""
            box = pixels(node, by)
            return box[0] + box[2] // 2, box[1] + box[3] // 2

        def at_rest(node, by=None):
            """The middle of a control, once it has come to rest."""
            x, y = centre(node, by)
            end = time.monotonic() + WAIT
            while True:
                time.sleep(0.05)
                again = centre(node, by)
                if again == (x, y):
                    break
                require(time.monotonic() < end, f'a control kept moving: {(x, y)}, then {again}')
                x, y = again
            return x, y

        def click(node, by=None):
            """Clicks a control where it has come to rest; answers where.

            A window manager that takes the click first (Openbox) holds the
            pointer until it passes the click on. The pointer waits there
            too: when Openbox was slow and the pointer had been told to go
            meanwhile, the control never answered the click (TEST-43).
            """
            x, y = at_rest(node, by)
            xdo('mousemove', str(x), str(y), 'click', '1', 'mousemove', str(x + 1), str(y))
            wait_for(
                lambda: xdo('getmouselocation').startswith(f'x:{x + 1} y:{y} '),
                lambda: f'a click at {x}, {y} to be passed on: the pointer is at {xdo("getmouselocation")}',
            )
            xdo('mousemove', '5', '5')
            return x, y

        # Bypass through the accessibility interface, as a screen reader's
        # user sets it. Where the toolkit offers no action for a check box
        # (GTK 4.14), the record says so and the pointer sets it.
        unchecked = settled(lambda: picture(pixels(bypass)), 'Bypass to be drawn')
        if args.face == 'qt6' or screen.has_action(bypass):
            screen.press(bypass)
            notes.append('Bypass can be set through the accessibility interface.')
        else:
            notes.append(
                'Bypass offers the accessibility interface no action: it is set by the keyboard or the pointer only.'
            )
            click(bypass)
        wait_for(lambda: one.state('bypass') == '1', 'Bypass to reach the plug-in')
        wait_for(lambda: screen.checked(bypass), 'the check box to show Bypass on')
        xdo('mousemove', '5', '5')
        # And the user sees it: what a screen reader is told is not what is
        # drawn. (A window whose picture stayed as it first was passed every
        # other step here.)
        wait_for(
            lambda: (now := settled(lambda: picture(pixels(bypass)), 'Bypass to be drawn')) != unchecked and now,
            'the check box to be drawn checked: its picture on the screen is as it was before',
        )

        # A tooltip appears by the pointer, not elsewhere on the screen.
        # The answer is how wide it was.
        def tooltip(when, of=None, whose="Bypass's"):
            px, py = at_rest(of or bypass)
            before = root_children(env)
            for step in (6, 3, 0):
                xdo('mousemove', str(px - step), str(py - step))
                time.sleep(0.15)

            def tip():
                for window, place in root_children(env).items():
                    if window not in before:
                        return place
                return None

            def missing():
                """Where all of it is, for a failure's message."""
                return (
                    f'{whose} tooltip {when}: the pointer was put at {px}, {py} and is at {xdo("getmouselocation")}; '
                    f'the control is now at {pixels(of or bypass)} (left, top, width, height), the window of the host '
                    f'at {place_of(top)} and the area in it at {place_of(area)}, {fills(area) or "not"} filled; '
                    f'windows shown before: {before}, and now: {root_children(env)}'
                )

            # Twice the same: a window's size is asked a moment before
            # whether it is shown.
            tx, ty, tw, th = wait_for(lambda: (first := tip()) and tip() == first and first, missing)
            apart = max(tx - px, px - (tx + tw), 0), max(ty - py, py - (ty + th), 0)
            require(
                max(apart) <= 80 * scale, f'{when}, the tooltip is at {tx}, {ty}, away from the pointer at {px}, {py}'
            )
            xdo('mousemove', '5', '5')

            def still_there():
                """What is on the screen that was not before, for a failure's message."""
                said = []
                for window, place in root_children(env).items():
                    if window in before:
                        continue
                    named = run(['xprop', '-id', str(window), 'WM_CLASS', 'WM_NAME', '_NET_WM_WINDOW_TYPE'], env)
                    state = re.search(r'Map State: (\w+)', run(['xwininfo', '-id', str(window)], env).stdout)
                    said.append(
                        f'window {window:#x} at {place}, {state.group(1) if state else "state unknown"}, '
                        + '; '.join(named.stdout.split('\n')).strip('; ')
                    )
                return (
                    f'the tooltip to go {when}: the pointer was put at 5, 5 and is at '
                    f'{xdo("getmouselocation")}; still on the screen: {" | ".join(said) or "nothing"}'
                )

            wait_for(lambda: tip() is None, still_there)
            return tw

        tooltip('on opening')

        # Bypass with the pointer, then from the keyboard with the pointer
        # elsewhere: a click gives the window the keyboard and it keeps it.
        click(bypass)
        wait_for(lambda: one.state('bypass') == '0', 'a click on Bypass to reach the plug-in')
        xdo('key', 'space')
        wait_for(lambda: one.state('bypass') == '1', 'Space on Bypass, with the pointer outside the window')
        require(host.count('host-key') == 0, "the host got the window's key press")

        # Tab goes round the window's controls and stays in the window: from
        # Bypass it reaches Choose Filter and comes back, and the host gets
        # none of the keys.
        def keyboard_x():
            return run(['xdotool', 'getwindowfocus', '-f'], env).stdout.strip()

        def with_focus():
            found = screen.focused(face)
            return found and f'{screen.role(found)} "{screen.text(found)}"'

        start = wait_for(with_focus, 'a control with the keyboard after a click on Bypass')
        require('Bypass' in start, f'after a click on Bypass the keyboard is with {start}')
        stops = []
        for _ in range(24):
            before = with_focus()
            xdo('key', 'Tab')
            stops.append(
                wait_for(
                    lambda before=before: (now := with_focus()) != before and now,
                    lambda before=before: (
                        f'Tab to move on from {before}, after {stops}: the keyboard is with {with_focus()}; '
                        f'the X server says window {keyboard_x()}\n{screen.listing(face)}'
                    ),
                    limit=5,
                )
            )
            if stops[-1] == start:
                break
        require(stops[-1] == start, f'Tab from {start} went to {", ".join(stops)} and did not come back')
        require(any(CHOOSE in stop for stop in stops), f'Tab from {start} did not reach Choose Filter: {stops}')
        require(host.count('host-key') == 0, "the host got the window's Tab keys")
        notes.append('Tab from Bypass goes to: ' + ', then '.join(stops) + '.')

        # A host that takes the keyboard back after every click in the
        # window: one built with JUCE gives it to a window of its own when
        # the window manager offers its window the keyboard, which Openbox
        # does at each click, and that lands after the window took it. The
        # keyboard comes back to the window, and Space goes to Bypass.
        (own_window,) = geometry(env, geometry(env, area)[1][0][0])[1]

        def host_takes_keyboard(mode):
            one.done(f'keys {mode}', f'keys {mode}')
            taken = host.count('keys-taken')
            was = one.state('bypass')
            click(bypass)
            wait_for(lambda: one.state('bypass') != was, 'a click on Bypass, in a host that takes the keyboard')
            if args.window_manager == 'openbox':
                wait_for(
                    lambda: host.count('keys-taken') > taken,
                    'the test host to take the keyboard after a click, as the window manager offers it',
                )
            wait_for(
                lambda: keyboard_x() == str(own_window[0]),
                lambda: (
                    f'the keyboard to come back to the window ({own_window[0]}) after the host took it ({mode}): '
                    f'the X server says window {keyboard_x()}'
                ),
            )
            xdo('key', 'space')
            wait_for(lambda: one.state('bypass') == was, 'Space on Bypass, in a host that takes the keyboard')
            require(host.count('host-key') == 0, 'a host that takes the keyboard after a click got the Space')
            one.done('keys off', 'keys off')

        host_takes_keyboard('on')
        if args.window_manager == 'openbox':
            # REAPER takes it twice with newer timestamps on activation.
            host_takes_keyboard('late')
            # And a host on a busy machine, after the window's first look.
            host_takes_keyboard('later')

        # The playback settings (VST3-13): Gain, Gain mode, Mix and Latency,
        # each by the name a screen reader is told, changed as a user
        # changes them and as the host does. No filter is loaded yet.
        def setting(roles, name):
            return wait_for(lambda: screen.named(face, roles, name), f'"{name}" in the accessibility list')

        def menu(name):
            def labelled():
                for node, _ in screen.walk(face):
                    if screen.role(node) == 'combo box' and name in screen.labels(node):
                        return node
                return None

            return wait_for(labelled, lambda: f'a menu a screen reader calls "{name}"\n{screen.listing(face)}')

        gain, gain_box = setting(('slider',), 'Gain'), setting(('text',), 'Gain value')
        mix, mix_box = setting(('slider',), 'Mix'), setting(('text',), 'Mix value')
        width_slider, width_box = setting(('slider',), 'Width'), setting(('text',), 'Width value')
        gain_mode, latency = menu('Gain mode'), menu('Latency')
        require(
            (one.state('gain'), one.state('mode'), one.state('mix'), one.state('latency'))
            == ('0.0', '0', '100.0', '0'),
            f'the settings a new instance starts with: {one.last("state ")}',
        )

        def changes():
            begun, ended = one.state('changes').split('/')
            return int(begun), int(ended)

        def says(box, value):
            try:
                return float(screen.typed(box)) == value
            except ValueError:
                return False

        own = keyboard_x()  # The window's own X11 window: it has the keyboard after the Tab keys.

        def enter(box, words, key='Return', presses=1):
            if presses == 1:
                click(box)
            else:
                xdo('mousemove', *(str(n) for n in centre(box)), 'click', '--repeat', str(presses), '1')
                xdo('mousemove', '5', '5')
            # At a click the window manager gives the host's window the
            # keyboard and the window takes it back: keys sent sooner than
            # a person types them would go to the host.
            wait_for(
                lambda: screen.has_keyboard(box),
                lambda: f'a click in a box to give it the keyboard, not {with_focus()}',
            )
            settled = 0
            end = time.monotonic() + WAIT
            while settled < 3:
                require(
                    time.monotonic() < end, f'the window to have the keyboard after a click in a box: {keyboard_x()}'
                )
                settled = settled + 1 if keyboard_x() == own else 0
                time.sleep(0.05)
            xdo('key', 'ctrl+a')
            xdo('type', '--', words)
            if key == 'Escape':
                wait_for(lambda: screen.typed(box) == words, 'the pending text to be visible before Escape')
            xdo('key', key)

        # A value typed in a setting's box is the setting's on Return, and
        # one change to the host; text that is not a number changes
        # nothing and the box shows the value again; leaving the box
        # enters its text too.
        before = changes()
        enter(gain_box, '-6')
        wait_for(lambda: one.state('gain') == '-6.0', 'Gain typed in its box to reach the plug-in')
        wait_for(lambda: changes() == (before[0] + 1, before[1] + 1), 'a typed Gain as one change to the host')
        enter(gain_box, 'loud')
        wait_for(lambda: says(gain_box, -6), lambda: f"Gain's box to show -6 again, not {screen.typed(gain_box)!r}")
        require(one.state('gain') == '-6.0', 'text that is not a number changed Gain')
        # A double click in the box, which selects in it, leaves the
        # keyboard with the window as a single click does. (The Qt program
        # took the keyboard back at the first press only, and what was
        # typed next went to the host.)
        enter(gain_box, '-9', presses=2)
        wait_for(lambda: one.state('gain') == '-9.0', 'Gain typed after a double click in its box')
        require(host.count('host-key') == 0, 'the host got keys typed after a double click in a box')
        enter(gain_box, '-6')
        wait_for(lambda: one.state('gain') == '-6.0', 'Gain typed in its box again')
        # The same value in other words: the box shows the setting's.
        enter(gain_box, '-6.000')
        wait_for(lambda: screen.typed(gain_box) != '-6.000', "Gain's box to show Gain's own text")
        require(says(gain_box, -6) and one.state('gain') == '-6.0', f'-6.000 entered: {one.last("state ")}')
        # Escape drops text not yet entered.
        one.done('keys late', 'keys late')
        enter(gain_box, '-40', key='Escape')
        one.done('keys off', 'keys off')
        wait_for(lambda: says(gain_box, -6), lambda: f"Escape to put Gain's value back, not {screen.typed(gain_box)!r}")
        xdo('key', 'Tab', 'shift+Tab')
        time.sleep(0.3)
        require(one.state('gain') == '-6.0', 'text dropped with Escape was entered on leaving the box')
        enter(gain_box, '-3', key='Tab')
        wait_for(lambda: one.state('gain') == '-3.0', 'Gain typed in its box and left with Tab')
        require(host.count('host-key') == 0, 'the host got keys typed in a box of the window')

        # A key on the slider is a change of its own, and the box follows.
        xdo('key', 'shift+Tab', 'shift+Tab')
        wait_for(
            lambda: (found := screen.focused(face)) and screen.role(found) == 'slider',
            lambda: f'the keyboard on the Gain slider, not {with_focus()}',
        )
        before = changes()
        xdo('key', 'Right')
        wait_for(lambda: float(one.state('gain')) > -3.0, 'the Right key on the Gain slider to raise Gain')
        wait_for(lambda: changes() == (before[0] + 1, before[1] + 1), 'a key on the slider as one change')
        wait_for(lambda: says(gain_box, float(one.state('gain'))), "Gain's box to follow its slider")

        # A drag is one change from the press to the release, and Ctrl-click
        # puts the default back without moving the handle to the pointer.
        enter(mix_box, '50')
        wait_for(lambda: one.state('mix') == '50.0', 'Mix typed in its box')
        left, upper, width, height = pixels(mix)
        middle = upper + height // 2
        before = changes()
        xdo('mousemove', str(left + width // 2), str(middle), 'mousedown', '1')
        wait_for(lambda: changes() == (before[0] + 1, before[1]), 'a press on the Mix slider to begin a change')
        for step in range(1, 6):
            xdo('mousemove', str(left + width // 2 + step * width // 20), str(middle))
        wait_for(lambda: 60 < float(one.state('mix')) < 90, lambda: f'a drag to raise Mix: {one.last("state ")}')
        require(changes() == (before[0] + 1, before[1]), f'a drag is not one open change: {one.last("state ")}')
        xdo('mouseup', '1')
        wait_for(lambda: changes() == (before[0] + 1, before[1] + 1), 'the release to end the change')
        wait_for(lambda: says(mix_box, float(one.state('mix'))), "Mix's box to follow its slider")
        xdo('mousemove', str(left + width // 4), str(middle), 'keydown', 'ctrl', 'click', '1', 'keyup', 'ctrl')
        wait_for(lambda: one.state('mix') == '100.0', lambda: f'Ctrl-click to put Mix back: {one.last("state ")}')
        xdo('mousemove', '5', '5')

        # A menu, from the keyboard: Space opens it in a window of its own
        # over the host's, an arrow moves and Return chooses.
        def on_menu(found):
            # The menu itself (Qt), or the button inside it, which GTK 4.6
            # calls a push button.
            if screen.role(found) == 'combo box':
                return True
            try:
                inside = screen.role(found.get_parent()) == 'combo box'
            except Exception:  # noqa: BLE001
                return False
            return inside and screen.role(found) in ('toggle button', *BUTTONS)

        def choose_in(node, box_before, key, what):
            click(box_before)
            xdo('key', 'Tab')
            wait_for(
                lambda: (found := screen.focused(face)) and on_menu(found),
                lambda: f'the keyboard on the {what} menu, not {with_focus()}',
            )
            windows = set(root_children(env))
            xdo('key', 'space')
            wait_for(lambda: set(root_children(env)) - windows, f"the {what} menu's list on the screen")
            xdo('key', key)
            xdo('key', 'Return')
            wait_for(lambda: not set(root_children(env)) - windows, f"the {what} menu's list to go")
            return node

        choose_in(latency, width_box, 'Down', 'Latency')
        wait_for(lambda: one.state('latency') == '1', lambda: f'Latency chosen in its menu: {one.last("state ")}')

        # A menu opened with the pointer, in a host that takes the keyboard back after the click, at the
        # click's time or later: the keyboard is the window's again with the list open and after it has gone,
        # so that the next keys are the menu's and not the host's.
        def menu_by_pointer(mode):
            one.done(f'keys {mode}', f'keys {mode}')
            taken = host.count('keys-taken')
            windows = set(root_children(env))
            click(latency)
            wait_for(lambda: set(root_children(env)) - windows, "the Latency menu's list, opened with the pointer")
            wait_for(
                lambda: host.count('keys-taken') > taken,
                'the test host to take the keyboard after a click on a menu',
            )
            wait_for(
                lambda: keyboard_x() == str(own_window[0]),
                lambda: (
                    f'the keyboard to come back to the window ({own_window[0]}) with a menu open ({mode}): '
                    f'the X server says window {keyboard_x()}'
                ),
            )
            require(
                set(root_children(env)) - windows,
                f"the Latency menu's list went as the keyboard came back to the window ({mode})",
            )
            xdo('key', 'Escape')
            wait_for(lambda: not set(root_children(env)) - windows, "the Latency menu's list to go at Escape")
            time.sleep(0.2)
            require(
                keyboard_x() == str(own_window[0]),
                f'the keyboard left the window after its menu closed ({mode}): window {keyboard_x()}',
            )
            # The next key is the menu's: Space opens its list again.
            xdo('key', 'space')
            wait_for(
                lambda: set(root_children(env)) - windows,
                lambda: (
                    f"Space to open the Latency menu's list again after it closed ({mode}): the keyboard is on "
                    f'{with_focus()}, and the host got {host.count("host-key")} keys'
                ),
            )
            xdo('key', 'Escape')
            wait_for(lambda: not set(root_children(env)) - windows, "the Latency menu's list to go again")
            one.done('keys off', 'keys off')

        if args.window_manager == 'openbox':
            menu_by_pointer('on')
            menu_by_pointer('late')
            require(one.state('latency') == '1', f'Escape in the Latency menu changed it: {one.last("state ")}')
            require(host.count('host-key') == 0, 'the host got a key of a menu opened with the pointer')
        # Gain takes no changes while a Gain mode sets it: its slider is
        # shown and cannot be moved, and its box takes no text.
        choose_in(gain_mode, gain_box, 'Down', 'Gain mode')
        wait_for(lambda: one.state('mode') == '1', lambda: f'Gain mode chosen in its menu: {one.last("state ")}')
        require(screen.enabled(mix) and screen.editable(mix_box), 'Mix is not said to take changes')
        wait_for(
            lambda: not screen.enabled(gain) and not screen.editable(gain_box),
            lambda: f'Gain to take no changes while a Gain mode sets it\n{screen.listing(face)}',
        )
        was = one.state('gain')
        enter(gain_box, '-20')
        time.sleep(0.3)
        require(one.state('gain') == was, 'Gain typed in its box changed Gain while a Gain mode sets it')
        require(host.count('host-key') == 0, "the host got the keys of the window's menus")

        # The host's own controls and automation: the window follows.
        one.done('set mode 0', 'host-set ')
        wait_for(
            lambda: screen.enabled(gain) and screen.editable(gain_box),
            lambda: f'Gain to take changes again in Manual\n{screen.listing(face)}',
        )
        one.done('set gain -12', 'host-set ')
        wait_for(
            lambda: says(gain_box, -12), lambda: f"Gain's box to show the host's -12, not {screen.typed(gain_box)!r}"
        )
        one.done('set mix 40', 'host-set ')
        wait_for(lambda: says(mix_box, 40), lambda: f"Mix's box to show the host's 40, not {screen.typed(mix_box)!r}")

        # The longest value text is one just inside an end of its range (-99.999999), and the box shows all of
        # it: the text ends at the box's right, so each digit more starts a digit further left. (GTK's box was
        # a character too narrow for "0.000001" on jrp's desktop, 27 December 2026; a box that cuts its text
        # starts the longer ones at the same place.) Where the text starts is read, not how wide it is drawn:
        # the box may have the keyboard, and its caret blinks at the text's end.
        def starts_in_box(value):
            # The box's own frame, which is not text: its round corners reach further in where the box
            # stands on half a pixel (150%).
            edge = round(4 * units)

            def start():
                left, top, width, height = pixels(gain_box)
                return drawn_from((left + edge, top + edge, width - 2 * edge, height - 2 * edge))

            # Where the value before starts, once two reads agree: its own picture may still be coming.
            before, end = start(), time.monotonic() + 3
            while time.monotonic() < end:
                time.sleep(0.15)
                again = start()
                if again == before:
                    break
                before = again
            one.done(f'set gain {value}', 'host-set ')
            wait_for(
                lambda: screen.typed(gain_box) == value,
                lambda: f"Gain's box to show the host's {value}, not {screen.typed(gain_box)!r}",
            )
            # The picture follows the text a screen reader is given, and not at once: on CI
            # (27 December 2026) three journeys took the value before's picture for this one's
            # in one of their reads. Each value here starts at least a digit from the one before
            # unless the box cuts it, so the reads begin once the text has moved. A box that cuts
            # it never moves it, and the reads then say so.
            end = time.monotonic() + 3
            while time.monotonic() < end:
                now = start()
                if now is not None and (before is None or abs(now - before) >= 3):
                    break
                time.sleep(0.05)
            # Longer than a caret's blink, should one ever stand before the text: without it the text
            # starts furthest right.
            reads = []
            for _ in range(7):
                reads.append(start())
                time.sleep(0.2)
            require(None not in reads, f"nothing was drawn in Gain's box for {value}")
            return max(reads)

        starts = [starts_in_box(value) for value in ('-99.9999', '-99.99999', '-99.999999')]
        digit = starts[0] - starts[1]
        require(
            digit >= 3 and starts[1] - starts[2] >= digit - 1,
            "Gain's box cuts its longest text: -99.9999, -99.99999 and -99.999999 start "
            f'{starts} pixels from its left edge',
        )
        one.done('set latency 0', 'host-set ')
        one.done('set mix 100', 'host-set ')
        one.done('set gain 0', 'host-set ')
        wait_for(lambda: says(gain_box, 0) and says(mix_box, 100), 'the settings as they were')
        notes.append('Gain, Gain mode, Mix and Latency: typed, dragged, reset, chosen and set by the host.')

        # Choose Filter: the dialog belongs to the host's window and gets
        # the keyboard.
        def dialog_since(before):
            for window in shown('^(Choose Filter|Compare With Another Filter)$', program=True) - before:
                return int(window)
            return None

        def dialog_for(path, opens=None):
            """Opens the file dialog, with the pointer unless `opens` does, and types a path into it.

            Returns its window.
            """
            before = shown('.')
            # A click carries the time that tells the window manager the
            # dialog is the user's doing, so the dialog must get the
            # keyboard without more ado.
            if opens:
                opens()
            else:
                click(screen.find(face, BUTTONS, CHOOSE))
            window = wait_for(lambda: dialog_since(before), 'the file dialog')
            owner = run(['xprop', '-id', str(window), 'WM_TRANSIENT_FOR'], env).stdout
            require(f'{top:#x}' in owner, f"the file dialog is not the host window's: {owner.strip()}")
            wait_for(
                lambda: run(['xdotool', 'getwindowfocus'], env).stdout.strip() == str(window),
                'the file dialog to get the keyboard',
            )
            if gtk_dialog:
                # GTK's dialog shows its box for a name at the first letter
                # typed, which says that the keyboard is the dialog's.
                xdo('key', 'slash')
                entry = wait_for(lambda: screen.focused_entry(dialog()), "the file dialog's box for a name")
                # The path goes into the box in one piece, as a paste does.
                # Typed key by key, its letters race the box's completion
                # of names, which adds an ending worked out for fewer
                # letters than have arrived by then ("room.wavwav"): GTK
                # 4's dialog on a busy machine, more often than not.
                screen.put(entry, str(path))
                wait_for(
                    lambda: screen.typed(entry) == str(path),
                    lambda: f'"{path}" in the file dialog\'s box, which shows "{screen.typed(entry)}"',
                )
            else:
                entry = wait_for(lambda: screen.focused_entry(face), "the file dialog's box for a name")
                for attempt in range(3):
                    xdo('key', 'ctrl+a')
                    xdo('type', '--delay', '8', str(path))
                    try:
                        wait_for(lambda: screen.typed(entry) == str(path), 'the typed path', limit=3)
                        break
                    except Failure:
                        require(attempt < 2, f'the file dialog shows "{screen.typed(entry)}", not the typed path')
            require(host.count('host-key') == 0, "the host got the file dialog's keys")
            return window

        def dialog():
            """What offers the file dialog to a screen reader.

            Qt's own dialog is the face's. The desktop's own is shown by the
            desktop's library in the same process, and is offered as a
            second application.
            """
            if not own_dialog:
                return face
            return next(
                (
                    application
                    for application in screen.applications()
                    if application != face and screen.process(application) == screen.process(face)
                ),
                None,
            )

        def dialog_button(name):
            # GTK 4.6 names a button by its label twice, first as written
            # with its underlined letter marked: "_Open Open".
            def found():
                marked = re.compile(rf'_?{name[0]}_?{re.escape(name[1:])} {re.escape(name)}')
                for node, _ in screen.walk(dialog()):
                    try:
                        said = node.get_name()
                    except Exception:  # noqa: BLE001, S112
                        continue
                    if screen.role(node) in BUTTONS and (said == name or marked.fullmatch(said)):
                        return node
                return None

            return wait_for(found, f"the file dialog's {name} button")

        def gone(window, why):
            wait_for(lambda: str(window) not in shown('.'), f'the file dialog to close {why}')
            if args.screen_reader:
                listened(env)

        def choose(path, opens=None):
            window = dialog_for(path, opens)
            screen.press(dialog_button('Open'))
            gone(window, 'after Open')

        choose(good)
        wait_for(lambda: one.state('filter') == 'room.wav', 'the chosen filter to load')
        wait_for(lambda: screen.find(face, LABELS, 'room.wav'), "the filter's name in the window")
        require(screen.find(face, LABELS, starts='2 in → 2 out') is not None, "no line of the filter's facts")

        # A file that would play far too loud at 0 dB is played in Auto
        # (Estimated), and Manual chosen in the menu then takes over the
        # gain that plays, so that the level stays: the note beside Gain
        # mode says which, and goes when Gain changes.
        loud = scratch / 'loud.wav'
        write_wav(loud, loud=True)
        choose(loud)
        wait_for(
            lambda: one.state('filter') == 'loud.wav' and one.state('mode') == '1',
            lambda: f'a file far too loud to play in Auto: {one.last("state ")}',
        )
        wait_for(
            lambda: screen.find(face, LABELS, starts='Set to Auto: this filter would play about'),
            lambda: f'the note that Gain mode was set to Auto\n{screen.listing(face)}',
        )
        choose_in(gain_mode, gain_box, 'Up', 'Gain mode')
        wait_for(
            lambda: one.state('mode') == '0' and float(one.state('gain')) < -12,
            lambda: f'Manual chosen in the menu to take over the gain that played: {one.last("state ")}',
        )
        wait_for(
            lambda: screen.find(face, LABELS, starts='Taken from Auto'),
            lambda: f'the note that Gain was taken from Auto\n{screen.listing(face)}',
        )
        wait_for(
            lambda: says(gain_box, float(one.state('gain'))),
            lambda: f"Gain's box to show the gain taken over, not {screen.typed(gain_box)!r}",
        )
        one.done('set gain 0', 'host-set ')
        wait_for(
            lambda: says(gain_box, 0) and not screen.find(face, LABELS, starts='Taken from Auto'),
            lambda: f'the note to go when Gain changed\n{screen.listing(face)}',
        )
        choose(good)
        wait_for(
            lambda: one.state('filter') == 'room.wav' and one.state('mode') == '0' and one.state('gain') == '0.0',
            lambda: f'the first filter again, in Manual at 0 dB: {one.last("state ")}',
        )

        # EDGE-14, EDGE-26, EDGE-13: Match loudness, with a few words beside
        # it, and Gain that keeps the level heard once it is cleared; Width,
        # by its box, a drag and the host; the box beside Latency, with why
        # no delay is reported. Nothing moves and the window keeps its size.
        match_box, delay_box = (
            wait_for(lambda name=name: screen.find(face, CHECKS, name), f'the box "{name}"')
            for name in ('Match loudness', "Report filter's delay")
        )

        def places_now():
            return [pixels(node) for node in (gain, gain_mode, match_box, mix, width_slider, latency, delay_box)]

        rows_at, rows_asked, rows_size = places_now(), one.count('asked '), fills(area)
        click(match_box)
        wait_for(lambda: one.state('match') == '1', lambda: f'Match loudness ticked: {one.last("state ")}')
        wait_for(
            lambda: screen.find(face, LABELS, 'adds 6.0 dB first'),
            lambda: f'what Match loudness does to room.wav\n{screen.listing(face)}',
        )
        wait_for(lambda: screen.checked(match_box), 'the box to be ticked')
        require(one.state('gain') == '0.0', f'Match loudness changed Gain: {one.last("state ")}')
        click(match_box)
        wait_for(
            lambda: one.state('match') == '0' and one.state('gain') == '6.0',
            lambda: f'Match loudness cleared, with Gain at the level heard: {one.last("state ")}',
        )
        wait_for(
            lambda: screen.find(face, LABELS, starts='Gain is 6.0 dB, which keeps the level you heard'),
            lambda: f'the note that Gain keeps the level\n{screen.listing(face)}',
        )
        one.done('set gain 0', 'host-set ')
        enter(width_box, '140')
        wait_for(lambda: one.state('width') == '140.0', lambda: f'Width typed in its box: {one.last("state ")}')
        wait_for(
            lambda: 690 <= screen.along(width_slider) <= 710,
            lambda: f"Width's slider at 140%: {screen.along(width_slider)}",
        )
        # What is selected in a box to type over stays selected while the
        # host changes that setting, or another one.
        enter(width_box, '140')
        # Several times: GTK lost it in one try of two.
        for command, box, shows, typed in (
            ('set mix 40', mix_box, 40, '130'),
            *(('set width 60', width_box, 60, typed) for typed in ('140', '130') * 3),
            ('set width 60', width_box, 60, '140'),
        ):
            xdo('key', 'ctrl+a')
            time.sleep(0.2)
            one.done(command, 'host-set ')
            wait_for(lambda box=box, shows=shows: says(box, shows), f'the box to show what "{command}" set')
            xdo('type', '--', typed)
            xdo('key', 'Return')
            wait_for(
                lambda typed=typed: float(one.state('width')) == float(typed),
                lambda command=command, typed=typed: (
                    f'{typed} typed over what was selected before "{command}": {one.last("state ")}'
                ),
            )
        one.done('set mix 100', 'host-set ')
        left, upper, across, height = pixels(width_slider)
        xdo('mousemove', str(left + across // 4), str(upper + height // 2), 'keydown', 'ctrl', 'click', '1')
        xdo('keyup', 'ctrl', 'mousemove', '5', '5')
        wait_for(lambda: one.state('width') == '100.0', lambda: f'Ctrl-click to put Width back: {one.last("state ")}')
        one.done('set width 60', 'host-set ')
        wait_for(lambda: says(width_box, 60), lambda: f"Width's box to show the host's 60: {screen.typed(width_box)!r}")
        one.done('set width 100', 'host-set ')
        click(delay_box)
        wait_for(lambda: one.state('delay') == '1', lambda: f"Report filter's delay ticked: {one.last('state ')}")
        wait_for(
            lambda: screen.find(face, LABELS, 'This filter has no delay of its own to report.'),
            lambda: f'why no delay is reported\n{screen.listing(face)}',
        )
        one.done('set delay 0', 'host-set ')
        wait_for(lambda: not screen.checked(delay_box), "the box to follow the host's own control")

        # Where Width does nothing to the filter, its controls take no
        # changes and the reason stands in place of the words under it.
        # GTK 4.6 lists a hidden one and does not say that it is (says_showing()).
        def words_show(text, *, unsaid):
            node = screen.find(face, LABELS, text)  # Qt lists a hidden one too, as not showing.
            if node is None:
                return False
            return (
                node.get_state_set().contains(screen.atspi.StateType.SHOWING) if screen.says_showing(face) else unsaid
            )

        require(words_show('As recorded', unsaid=True), "the words under Width's slider")
        crossed = scratch / 'crossed.cfg'
        crossed.write_text('48000 2 2 0\n0 0\n0 0\nroom.wav\n0\n0\n1\nroom.wav\n1\n1\n0\n', encoding='utf-8')
        choose(crossed)
        wait_for(
            lambda: (
                screen.find(face, LABELS, starts='Width is off for this filter')
                and not screen.enabled(width_slider)
                and not screen.editable(width_box)
                and not words_show('As recorded', unsaid=False)
            ),
            lambda: f'why Width does nothing to a filter that crosses the channels\n{screen.listing(face)}',
        )
        require(
            (places_now(), one.count('asked '), fills(area)) == (rows_at, rows_asked, rows_size),
            f'the notes moved the settings: from {rows_at} to {places_now()}',
        )
        notes.append("Match loudness, Width and Report filter's delay: ticked, typed, reset, set by the host, refused.")
        choose(good)
        wait_for(lambda: one.state('filter') == 'room.wav', 'the first filter once more')

        # EDGE-20: what the project does with each speaker, in words, with
        # the box and the reset button. Each question is asked in the
        # window, with the keyboard on Cancel, and nothing changes until it
        # is answered.
        def button(name):
            return screen.find(face, BUTTONS, name)

        def with_keyboard_on(name):
            return (found := screen.focused(face)) and screen.text(found) == name

        def asked_about(title):
            question = wait_for(
                lambda: screen.find(face, LABELS, starts=title),
                lambda: f'the question "{title}" in the window\n{screen.listing(face)}',
            )
            wait_for(
                lambda: with_keyboard_on('Cancel'), lambda: f'the keyboard on Cancel at "{title}", not {with_focus()}'
            )
            require(title in button('Cancel').get_description(), 'Cancel does not tell a screen reader the question')
            return screen.content(question)

        def no_question(why):
            wait_for(lambda: button('Cancel') is None, f'the question to go {why}')

        room_asked, room_size = one.count('asked '), fills(area)
        never = screen.find(face, CHECKS, 'Never play unfiltered sound')
        reset_all = button('Reset All Alignment…')
        require(never is not None and reset_all is not None, f"the speakers' controls\n{screen.listing(face)}")
        require(
            screen.find(face, LABELS, 'No speaker is adjusted.') is not None and not screen.enabled(reset_all),
            f'a project that adjusts no speaker has something to reset\n{screen.listing(face)}',
        )
        click(never)
        wait_for(lambda: one.last('speakers ').startswith('speakers protect=1'), 'the box to protect the speakers')
        click(never)
        asked_about('Allow unfiltered sound?')
        wait_for(lambda: screen.checked(never), 'the box to stay ticked until the question is answered')
        xdo('key', 'Escape')
        no_question('at Escape')
        wait_for(
            lambda: with_keyboard_on('Never play unfiltered sound'),
            lambda: f'the keyboard back on the box after Escape, not {with_focus()}',
        )
        require(one.last('speakers ').startswith('speakers protect=1'), 'Escape allowed unfiltered sound')
        xdo('key', 'space')
        asked_about('Allow unfiltered sound?')
        xdo('key', 'shift+Tab')
        wait_for(lambda: with_keyboard_on('Allow'), lambda: f'the keyboard on Allow, not {with_focus()}')
        xdo('key', 'Return')
        no_question('once answered')
        wait_for(lambda: one.last('speakers ').startswith('speakers protect=0'), 'Allow to lift the protection')
        wait_for(lambda: not screen.checked(never), 'the box to be cleared')
        # Speakers set elsewhere (on a Mac, or by a preset) and reset here.
        one.done('speaker 2 mute 1', 'speaker-set ')
        one.done('speaker 2 name <b>Left</b> treble', 'speaker-set ')
        muted = 'Out 2, <b>Left</b> treble: muted'
        wait_for(
            lambda: screen.find(face, LABELS, muted),
            lambda: f'the muted speaker in the window, letter for letter\n{screen.listing(face)}',
        )
        wait_for(lambda: screen.enabled(reset_all), 'the reset button to have something to reset')
        if args.keep and shutil.which('import') and 'WAYLAND_DISPLAY' not in env:
            time.sleep(0.3)
            run(['import', '-window', str(top), str(Path(args.keep) / f'{kept_as}-speakers.png')], env)
        # The longest name there can be, as wide as letters go and with no
        # space to break it at: the row shortens it and keeps what is set.
        reset_place = pixels(reset_all)
        one.done('speaker 2 name ' + 'W' * 64, 'speaker-set ')
        wait_for(
            lambda: (
                (found := screen.find(face, LABELS, starts='Out 2, WWW')) and screen.text(found).endswith('…: muted')
            ),
            lambda: f'the longest name in the window\n{screen.listing(face)}',
        )
        time.sleep(0.3)
        require(
            (one.count('asked '), fills(area), pixels(reset_all)) == (room_asked, room_size, reset_place),
            f"a speaker's long name changed the window: {fills(area)}, was {room_size}, "
            f'with the reset button at {pixels(reset_all)}, was {reset_place}',
        )
        one.done('speaker 2 name <b>Left</b> treble', 'speaker-set ')
        wait_for(lambda: screen.find(face, LABELS, muted), 'the shorter name again')
        click(reset_all)
        words = asked_about('Reset the alignment of every speaker?')
        require(muted in words, f'the question does not say what it removes: {words}')
        if args.keep and shutil.which('import') and 'WAYLAND_DISPLAY' not in env:
            time.sleep(0.3)
            run(['import', '-window', str(top), str(Path(args.keep) / f'{kept_as}-question.png')], env)
        xdo('key', 'Return')
        no_question('at Return on Cancel')
        require(muted in one.last('speakers '), 'Return on Cancel reset the speakers')
        click(reset_all)
        asked_about('Reset the alignment of every speaker?')
        # Changed since it was asked: it asks again, with what is there now.
        one.done('speaker 1 trim -3', 'speaker-set ')
        click(button('Reset'))
        wait_for(
            lambda: (
                (found := screen.find(face, LABELS, starts='Reset the alignment'))
                and 'Out 1: \u22123.0 dB' in screen.content(found)
            ),
            lambda: f'the question asked again with the new trim\n{screen.listing(face)}',
        )
        require(muted in one.last('speakers '), 'a reset did more than its question said')
        click(button('Reset'))
        no_question('once the speakers are reset')
        wait_for(lambda: one.last('speakers ').strip() == 'speakers protect=0', 'Reset to reset every speaker')
        wait_for(lambda: not screen.enabled(reset_all), 'the reset button to have nothing to reset')
        # A filter that feeds the speakers differently leaves their settings
        # and says so, until the notice is read. With Bypass off, under
        # which these routes are silent and the window says that first.
        click(bypass)
        wait_for(lambda: one.state('bypass') == '0', 'Bypass off for the crossed routes')
        one.done('speaker 2 mute 1', 'speaker-set ')
        crossed = scratch / 'crossed.cfg'
        crossed.write_text('48000 2 2 0\n0 0\n0 0\nroom.wav\n0\n0.0\n1.0\nroom.wav\n1\n1.0\n0.0\n', encoding='utf-8')
        choose(crossed)
        wait_for(lambda: one.state('filter') == 'crossed.cfg', 'the filter with crossed routes to load')
        notice = 'Warning: The speaker settings stay as they were'
        wait_for(
            lambda: screen.find(face, LABELS, starts=notice) and button('OK'),
            lambda: f'the notice about the speakers\n{screen.listing(face)}',
        )
        require(button('Cancel') is None, 'a notice offers Cancel')
        # The keyboard stays on OK while something else changes: the next
        # Space is for the notice, not for the box that protects speakers.
        # The window takes the keyboard back a tenth of a second after its
        # dialog closed (KeyboardWait), and a key before that is the
        # host's: the X server says when, not the toolkit, since Qt 6.2
        # tells a screen reader that a control has the keyboard while the
        # host still has it. (Three Qt journeys of one run with Qt 6.2.4
        # each lost their first Tab here to the host, 28 December 2026.)
        wait_for(
            lambda: keyboard_x() == str(own_window[0]) and with_focus(),
            lambda: (
                f'the keyboard to come back to the window ({own_window[0]}) after the file dialog: the X server '
                f'says window {keyboard_x()}, and the window says {with_focus()}'
            ),
            limit=5,
        )
        for _ in range(20):
            if with_keyboard_on('OK'):
                break
            xdo('key', 'Tab')
            time.sleep(0.1)
        require(with_keyboard_on('OK'), f'Tab does not reach OK: {with_focus()}')
        require(
            host.count('host-key') == 0,
            f'the host got a Tab meant for the notice: the X server says window {keyboard_x()}, '
            f'the window is {own_window[0]}',
        )
        one.done('set gain -6', 'host-set ')
        wait_for(lambda: one.state('gain') == '-6.0', lambda: f'the gain the host set: {one.last("state ")}')
        wait_for(lambda: says(gain_box, -6), 'the gain the host set, in the window')
        require(with_keyboard_on('OK'), f'a change took the keyboard from OK to {with_focus()}')
        xdo('key', 'space')
        wait_for(
            lambda: button('OK') is None and screen.find(face, LABELS, starts=notice) is None,
            lambda: f'the notice to go once it was read\n{screen.listing(face)}',
        )
        require(one.last('speakers ').startswith('speakers protect=0'), 'Space on OK ticked the box')
        one.done('set gain 0', 'host-set ')
        one.done('speaker 2 mute 0', 'speaker-set ')
        one.done('speaker 2 name', 'speaker-set ')
        choose(good)
        wait_for(lambda: one.state('filter') == 'room.wav', 'the first filter after the crossed one')
        click(bypass)
        wait_for(lambda: one.state('bypass') == '1', 'Bypass on again')
        require(host.count('host-key') == 0, "the host got the keys of the speakers' controls")
        require((one.count('asked '), fills(area)) == (room_asked, room_size), "the speakers changed the window's size")

        # EDGE-4: a second filter from the filter menu, the two switched with
        # the pointer and the keyboard, matched, renamed in the window, and
        # one removed and put back. No row changes the window's size.
        room_asked = one.count('asked ')
        half = scratch / 'half.cfg'
        half.write_text('48000 2 2 0\n0 0\n0 0\nroom.wav\n0\n0.5\n0.0\nroom.wav\n1\n1.5\n1.0\n', encoding='utf-8')

        def from_menu(title, place):
            """Chooses the item at `place` of the filter menu, opened with the pointer, with the keyboard.

            By its place: Qt tells a screen reader of a menu's items by
            events and does not list them. GTK opens a menu at its first
            item.
            """
            windows = set(root_children(env))
            click(wait_for(lambda: screen.find(face, MENU_BUTTONS, 'Filter menu'), "the filter menu's button"))
            wait_for(lambda: set(root_children(env)) - windows, 'the filter menu on the screen')
            if args.face == 'gtk4':
                wait_for(
                    lambda: screen.find(face, ('menu item',), starts=title),
                    lambda: f'"{title}" in the filter menu\n{screen.listing(face)}',
                )
            time.sleep(0.2)
            xdo('key', *['Down'] * (place + (args.face == 'qt6')), 'Return')

        def comparing(words):
            wait_for(
                lambda: one.last('compared ').strip() == f'compared {words}',
                lambda: f'"{words}", not "{one.last("compared ")}"\n{screen.listing(face)}',
            )

        def side(starts):
            return wait_for(
                lambda: screen.find(face, (*BUTTONS, *LABELS), starts=starts),
                lambda: f'"{starts}" in the window\n{screen.listing(face)}',
            )

        choose(half, lambda: from_menu('Compare With Another Filter…', 1))
        comparing('A=room.wav B=half.cfg plays=A levels=1 timing=0')
        side('Playing A · room.wav')
        play = side('Play B · half.cfg')
        require('matched' in screen.text(play), f'what was done to its level: {screen.text(play)}')
        require(side('Click A or B to hear it.'), 'how to use the pair')
        if args.keep and shutil.which('import') and 'WAYLAND_DISPLAY' not in env:
            time.sleep(0.3)
            run(['import', '-window', str(top), str(Path(args.keep) / f'{kept_as}-comparison.png')], env)
        click(play)
        comparing('A=room.wav B=half.cfg plays=B levels=1 timing=0')
        side('Playing B')
        for letter, plays in (('A', 'A'), ('B', 'B')):
            # The button that was pressed has gone: the other's has the
            # keyboard, so Space switches back.
            wait_for(
                lambda letter=letter: f'"Play {letter} ' in (with_focus() or ''),
                lambda letter=letter: f'the keyboard on Play {letter}, not {with_focus()}',
            )
            xdo('key', 'space')
            comparing(f'A=room.wav B=half.cfg plays={plays} levels=1 timing=0')
        levels = screen.find(face, CHECKS, 'Match levels')
        require(screen.checked(levels), 'Match levels is on at first')
        click(levels)
        comparing('A=room.wav B=half.cfg plays=B levels=0 timing=0')

        def naming(holds='half.cfg'):
            from_menu('Rename B…', 3)
            box = wait_for(
                lambda: (found := screen.focused_entry(face)) and screen.typed(found) == holds and found,
                lambda: f"the box for the filter's name, not {with_focus()}\n{screen.listing(face)}",
            )
            require(button('Rename') and button('Cancel'), "the name's buttons")
            return box

        naming()
        xdo('key', 'Escape')
        no_question('at Escape in the box for a name')
        wait_for(lambda: 'Filter menu' in (with_focus() or ''), lambda: f'the keyboard back, not {with_focus()}')
        box = naming()
        xdo('type', '--delay', '8', '<b>Nig')
        wait_for(
            lambda: screen.typed(screen.focused_entry(face)) == '<b>Nig',
            lambda: (
                f'the name typed in place of the old one: the box holds "{screen.typed(box)}" and '
                f'the keyboard is with {with_focus()}'
            ),
        )
        # Chosen again, it has the keyboard again, and typing goes on.
        naming('<b>Nig')
        xdo('type', '--delay', '8', 'ht')
        xdo('key', 'Return')
        no_question('once named')
        comparing('A=room.wav B=<b>Night plays=B levels=0 timing=0')
        side('Playing B · <b>Night')
        from_menu('Remove B · <b>Night', 6)
        comparing('none')  # Remove B.
        wait_for(lambda: one.state('filter') == 'room.wav', 'the other filter to play on alone')
        wait_for(
            lambda: screen.find(face, BUTTONS, starts='Play ') is None or not screen.enabled(play),
            lambda: f'the rows to go\n{screen.listing(face)}',
        )
        from_menu('Put Back <b>Night', 3)
        comparing('A=room.wav B=<b>Night plays=B levels=0 timing=0')
        from_menu('Remove B · <b>Night', 6)
        comparing('none')
        # A name too long for the box, left as it is, is not cut to the box.
        long_half = scratch / f'{"h" * 240}.cfg'
        long_half.write_bytes(half.read_bytes())
        choose(long_half, lambda: from_menu('Compare With Another Filter…', 1))
        comparing(f'A=room.wav B={long_half.name} plays=A levels=1 timing=0')
        click(side('Play B · hhh'))
        comparing(f'A=room.wav B={long_half.name} plays=B levels=1 timing=0')
        naming('h' * 200)
        xdo('key', 'Return')
        no_question('at a long name left as it was')
        comparing(f'A=room.wav B={long_half.name} plays=B levels=1 timing=0')
        from_menu('Remove B', 6)
        comparing('none')
        require(host.count('host-key') == 0, "the host got the comparison's keys")
        require((one.count('asked '), fills(area)) == (room_asked, room_size), "two filters changed the window's size")

        # Names far longer than the window is wide, loaded and refused: the
        # window stays the size of the host's, with Bypass in it and in
        # reach of the pointer, and the view asks the host for no more
        # room. The whole name is still there for a screen reader. (The
        # earlier window grew to the width of the name, to more than twice
        # the host's, and stayed so.)
        long_good, long_bad = scratch / ('M' * 90 + '.wav'), scratch / ('N' * 90 + '.wav')
        write_wav(long_good)
        long_bad.write_text('not a sound file', encoding='utf-8')
        asked = one.count('asked ')

        def stays_in_host(when):
            require(fills(area) == size, f"{when}, the face's window is {fills(area)} in an area of {size}")
            box = pixels(bypass)
            require(within(box, *place_of(area)), f'{when}, Bypass is at {box}, outside the area at {place_of(area)}')
            for _ in range(2):
                wanted = '0' if one.state('bypass') == '1' else '1'
                clicked = click(bypass)
                wait_for(
                    lambda wanted=wanted: one.state('bypass') == wanted,
                    lambda clicked=clicked: f'a click on Bypass at {clicked} {when}',
                )
            require(one.count('asked ') == asked, f'{when}, the view asked the host for more room')

        choose(long_good)
        wait_for(lambda: one.state('filter') == long_good.name, 'the filter with a long name to load')
        wait_for(lambda: screen.find(face, LABELS, long_good.name), "the long name's whole text for a screen reader")
        stays_in_host('with a long name loaded')
        choose(long_bad)
        wait_for(lambda: long_bad.name in (one.state('refused') or ''), 'the refusal of a long name')
        headline = wait_for(
            lambda: screen.find(face, LABELS, starts='Problem: Could not load'),
            'the refusal of a long name in the window',
        )
        require(long_bad.name in screen.content(headline), 'the refusal does not name the long file')
        stays_in_host('with a long name refused')
        # A name that would be bold text if it were read as HTML: it is
        # shown and offered to a screen reader letter for letter, in the
        # top line and in the tooltip. GTK's markup is stricter than Qt's
        # HTML and refuses a tag that is never closed (which a file's name
        # cannot do: no "/"), so for GTK the name is one that its markup
        # would draw as "room.wav" with a letter of no width before it.
        tagged = scratch / ('<b>room.wav' if args.face == 'qt6' else '&#8203;room.wav')
        write_wav(tagged)
        choose(tagged)
        wait_for(lambda: one.state('filter') == tagged.name, 'the filter whose name markup would change to load')
        named = wait_for(
            lambda: screen.find(face, LABELS, tagged.name), 'the name that markup would change, letter for letter'
        )
        require(named.get_description() == tagged.name, f'its tooltip is offered as "{named.get_description()}"')
        # What is drawn, which a screen reader's texts do not say: read as
        # HTML the name would be drawn as "room.wav", as wide as the first
        # filter's name is. The tooltip the same.
        tagged_drawn = settled(lambda: drawn_width(pixels(named)), 'the name that markup would change to be drawn')
        tagged_tip = tooltip('for a name that markup would change', named, "the name's")
        choose(good)
        wait_for(lambda: one.state('filter') == 'room.wav', 'the first filter to load again')
        named = wait_for(lambda: screen.find(face, LABELS, 'room.wav'), "the first filter's name in the window again")
        plain_drawn = settled(lambda: drawn_width(pixels(named)), "the first filter's name to be drawn")
        plain_tip = tooltip("for the first filter's name", named, "the name's")
        # Nothing of the longer name is left beside the shorter one that
        # follows it. A renderer that redraws only where it finds a change
        # can leave a pixel of the old name at its far end: GTK 4.22's
        # plain renderer does with Noto Sans at 10 points, the font this
        # test asks for. A window that changes size is drawn afresh.
        held = fills(area)
        one.done(f'area {held[0] + 2} {held[1]}', 'sized ')
        wait_for(lambda: fills(area) == (held[0] + 2, held[1]), "the face's window to be drawn afresh, a little wider")
        fresh_drawn = settled(lambda: drawn_width(pixels(named)), "the first filter's name to be drawn afresh")
        one.done(f'area {held[0]} {held[1]}', 'sized ')
        wait_for(lambda: fills(area) == held, "the face's window to return to its size")
        require(
            plain_drawn == fresh_drawn,
            f'"room.wav" is drawn {plain_drawn} wide after a longer name and {fresh_drawn} when drawn afresh: '
            'something of the longer name is still drawn beside it',
        )
        brackets = round(BRACKETS * scale)
        # A name that does not fit is shortened, and says nothing here: the
        # desktop's own look may leave the name less room than Qt's.
        room = pixels(named)[2] - plain_drawn
        require(
            room >= 4 * brackets or own_dialog or args.face != 'qt6',
            f'"room.wav" has {room} pixels to spare: too few to compare names',
        )
        if room >= 4 * brackets:
            require(
                tagged_drawn >= plain_drawn + brackets,
                f'"{tagged.name}" is drawn {tagged_drawn} wide and "room.wav" {plain_drawn}: '
                'it is not drawn letter for letter',
            )
        require(
            tagged_tip >= plain_tip + brackets,
            f'the tooltip of "{tagged.name}" is {tagged_tip} wide and that of "room.wav" {plain_tip}: '
            'it is not shown letter for letter',
        )
        # Spaces in a row are part of a name: the tooltip keeps them.
        widths = []
        for spaces in (10, 1):
            spaced = scratch / f'a{" " * spaces}b.wav'
            write_wav(spaced)
            choose(spaced)
            wait_for(lambda spaced=spaced: one.state('filter') == spaced.name, 'the filter with spaces to load')
            named = wait_for(lambda spaced=spaced: screen.find(face, LABELS, spaced.name), 'the name with its spaces')
            widths.append(tooltip(f'for a name with {spaces} spaces', named, "the name's"))
        require(
            widths[0] >= widths[1] + brackets,
            f'the tooltip of a name with ten spaces is {widths[0]} wide and with one space {widths[1]}: '
            'the spaces are not shown',
        )
        notes.append(
            f'"{tagged.name}" drawn {tagged_drawn} wide and "room.wav" {plain_drawn}, with {room} to spare; '
            f'their tooltips {tagged_tip} and {plain_tip}. Tooltips of "a b.wav" with ten spaces and with one: '
            f'{widths[0]} and {widths[1]}.'
        )
        choose(good)
        wait_for(lambda: one.state('filter') == 'room.wav', 'the first filter to load once more')
        wait_for(lambda: screen.find(face, LABELS, 'room.wav'), "the first filter's name in the window once more")
        stays_in_host('with a short name again')

        # A refused file: what was refused, and what still plays.
        choose(bad)
        wait_for(lambda: (one.state('refused') or '').startswith('Could not load'), 'the refusal')
        headline = wait_for(
            lambda: screen.find(face, LABELS, starts='Problem: Could not load'), 'the refusal in the window'
        )
        require('notes.wav' in screen.content(headline), 'the refusal does not name the file')
        notes.append('Offered to a screen reader after a refusal:\n' + screen.listing(face))

        def kept(name):
            # Bypass is on here, so the filter is "still selected", not "still playing".
            return any(
                f'The filter “{name}” is still selected' in screen.content(node) for node, _ in screen.walk(face)
            )

        require(kept('room.wav'), 'the window does not say which filter is kept')
        require(one.state('filter') == 'room.wav', 'the refused file replaced the filter')
        if args.keep and shutil.which('import'):
            # The host's window where the X screen holds no picture (on_screen()).
            whole_picture = str(top) if 'WAYLAND_DISPLAY' in env else 'root'
            run(['import', '-window', whole_picture, str(Path(args.keep) / f'{kept_as}.png')], env)

        # After the dialog the keyboard is the window's again, without a
        # click, and with the control that had it: Space on Choose Filter
        # opens the dialog again. (Left with the host, Space would start
        # its transport.)
        (holder,) = geometry(env, area)[1]
        (inside,) = geometry(env, holder[0])[1]

        def keyboard():
            # -f: the window itself, not the top-level window it is in.
            return run(['xdotool', 'getwindowfocus', '-f'], env).stdout.strip()

        # The desktop's own dialog takes a varying time to go, and the
        # window must wait for it each time: several times over, since the
        # earlier code got the keyboard back about every second time.
        for time_round in range(GTK_ROUNDS if gtk_dialog else 1):
            try:
                wait_for(lambda: keyboard() == str(inside[0]), 'the keyboard', limit=5)
            except Failure:
                raise Failure(
                    f'after the dialog the keyboard is with window {keyboard()}, not the '
                    f"plug-in's window {inside[0]} (the host's are {top} and {area}), on closing "
                    f'the dialog for time {time_round + 1}'
                ) from None
            before = shown('.')
            xdo('key', 'space')
            window = wait_for(
                lambda before=before: dialog_since(before), 'Space after the dialog to reach Choose Filter'
            )
            require(host.count('host-key') == 0, "the host got the window's keys after the dialog")
            screen.press(dialog_button('Cancel'))
            gone(window, 'after Cancel')

        # The window takes the keyboard back a moment after its dialog
        # closes, and by then the user may have gone on. Opening the dialog
        # again at once: the keyboard stays with the new dialog. (The first
        # is moved from over the button, so that the click reaches it.)
        def with_keyboard():
            return run(['xdotool', 'getwindowfocus'], env).stdout.strip()

        def aside(window, point):
            """Moves a dialog from over a point of the screen that is to be clicked.

            To one side of the point, whichever the window manager allows:
            where the host's window is belongs to the window manager, which
            may leave no room clear of all of it, and may keep a dialog
            whole on the screen wherever it is sent (Mutter 50). The X
            server says which window is at the point.
            """
            x, y = point
            width, height = geometry(env, window)[0]
            gap = 150  # More than a window manager's frame and its shadow.

            def at_point():
                xdo('mousemove', str(x), str(y))
                return re.search(r'window:(\d+)', xdo('getmouselocation')).group(1)

            for left, upper in (
                (x + gap, place_of(window)[1]),
                (max(x - gap - width, 0), place_of(window)[1]),
                (place_of(window)[0], y + gap),
                (place_of(window)[0], max(y - gap - height, 0)),
            ):
                xdo('windowmove', str(window), str(left), str(upper))
                try:
                    wait_for(lambda: at_point() != str(window), 'the file dialog to move', limit=2)
                except Failure:
                    continue
                time.sleep(0.2)  # A window manager's frame follows its window.
                if at_point() != str(window):
                    return
            raise Failure(
                f'the file dialog ({width} x {height}, now at {place_of(window)}) could not be moved from over {point}'
            )

        def open_dialog():
            before = shown('.')
            click(chooser)
            window = wait_for(lambda: dialog_since(before), 'the file dialog')
            wait_for(lambda: with_keyboard() == str(window), 'the file dialog to get the keyboard')
            aside(window, centre(chooser))
            return window

        chooser = screen.find(face, BUTTONS, CHOOSE)
        window = open_dialog()
        xdo('mousemove', *(str(n) for n in centre(chooser)))
        if own_dialog or args.screen_reader:
            # The desktop's own dialog is on a connection of its own, and
            # the X server orders a key for it and a click for the window
            # only within each connection: "at once" cannot be had to order.
            # Nor with a screen reader, which a toolkit asks about each key
            # before it uses it, and not about a click.
            again = window
        else:
            # Escape closes the dialog and the click follows in the same
            # breath: the X server hands the program the two in that order,
            # and the program, held meanwhile, reads them together. The
            # dialog open now is among the windows before, so that it is
            # not taken for the new one while the program has yet to wake.
            before = shown('.')
            (held,) = programs()
            os.kill(held, signal.SIGSTOP)
            try:
                xdo('key', 'Escape', 'click', '1')
            finally:
                os.kill(held, signal.SIGCONT)
            again = wait_for(lambda: dialog_since(before), 'the file dialog, opened again as soon as it closed')
            wait_for(lambda: with_keyboard() == str(again), 'the dialog opened again to get the keyboard')
            time.sleep(3 * KEYBOARD_BACK)
            require(
                with_keyboard() == str(again),
                f'the keyboard was taken from a dialog opened again at once: it is with window {with_keyboard()}',
            )
        xdo('mousemove', '5', '5')
        # Going to another program's window as the dialog closes: the
        # keyboard stays there.
        elsewhere = subprocess.Popen(
            ['xev', '-geometry', '300x200+1900+100'], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
        )
        try:
            another = int(
                wait_for(lambda: next(iter(shown('Event Tester', program=True)), None), "another program's window")
            )
            managed(another)
            spot = geometry(env, another)[0]
            there = place_of(another)
            there = (there[0] + spot[0] // 2, there[1] + spot[1] // 2)
            aside(again, there)
            cancel = dialog_button('Cancel')
            xdo('mousemove', str(there[0]), str(there[1]))
            screen.press(cancel)
            xdo('click', '1')
            gone(again, 'after Cancel')
            wait_for(lambda: with_keyboard() == str(another), "another program's window to get the keyboard")
            time.sleep(3 * KEYBOARD_BACK)
            require(
                with_keyboard() == str(another),
                "the keyboard was taken from another program's window that the user went to as the dialog "
                f'closed: it is with window {with_keyboard()}',
            )
        finally:
            elsewhere.terminate()
            elsewhere.wait()
        xdo('mousemove', '5', '5')
        click(bypass)
        wait_for(lambda: one.state('bypass') == '0', 'a click on Bypass after the dialog')
        xdo('key', 'space')
        wait_for(lambda: one.state('bypass') == '1', 'Space on Bypass after the dialog')

        # The host saves the project here: room.wav, Bypass on.
        one.done('save', 'saved')

        # A dialog the user cancels changes nothing (its Cancel button:
        # the first Escape only closes the list of names that typing opens).
        window = dialog_for(third)
        # The face's own dialog is to be answered first: a click on Bypass
        # behind it changes nothing. (The desktop's dialog in Qt's place
        # is another matter, and is not asked.)
        if not own_dialog:
            # Clear of Bypass, so that it is the host's window that is
            # clicked, wherever the window manager put the dialog.
            aside(window, centre(bypass))
            was = one.state('bypass')
            click(bypass)
            time.sleep(0.3)
            require(one.state('bypass') == was, 'a click behind the open file dialog changed Bypass')
        screen.press(dialog_button('Cancel'))
        gone(window, 'after Cancel')
        time.sleep(0.3)
        require(one.state('filter') == 'room.wav' and kept('room.wav'), 'a cancelled dialog changed the filter')

        # Ardour closes the editor by hiding it, leaving the view
        # attached. Its dialog must go too, even with a valid file ready.
        window = dialog_for(third)
        one.done('hide', 'hidden')
        gone(window, 'when the host hid the editor')
        one.done('show', 'unhidden')
        managed(top)
        wait_for(lambda: fills(area), 'the editor to fill the reopened window')
        if str(window) in shown('.'):
            raise Failure(f'the old dialog returned with the editor: {described(window)}')
        require(one.state('filter') == 'room.wav' and kept('room.wav'), 'a hidden dialog changed the filter')

        # The user loads another filter, opens the dialog again, and the
        # host restores the project while it is open: the dialog closes by
        # itself, since its choice would be for the project that was there
        # before, and the window shows the restored project.
        choose(third)
        wait_for(lambda: one.state('filter') == 'hall.wav', 'the next chosen filter to load')
        click(bypass)
        wait_for(lambda: one.state('bypass') == '0', 'Bypass off before the restore')
        window = dialog_for(third)
        one.done('restore', 'restored')
        gone(window, 'when the project was restored under it')
        wait_for(lambda: one.state('filter') == 'room.wav', 'the restored filter')
        wait_for(lambda: screen.find(face, LABELS, 'room.wav'), "the restored filter's name in the window")
        wait_for(lambda: screen.checked(bypass), 'the restored Bypass in the window')
        time.sleep(0.5)
        # The dialog was closed for the user, who may be anywhere by now:
        # the window does not take the keyboard as it does when they close
        # the dialog themselves.
        require(
            keyboard_x() != str(inside[0]),
            'the window took the keyboard after a dialog that the restore closed',
        )
        require(
            one.state('filter') == 'room.wav' and one.state('bypass') == '1' and not logged('hall.wav'),
            'the dialog that was open at the restore changed the restored project',
        )
        # And the next choice is carried out.
        choose(third)
        wait_for(lambda: one.state('filter') == 'hall.wav', 'a filter chosen after the restore to load')
        one.done('restore', 'restored')
        wait_for(lambda: screen.find(face, LABELS, 'room.wav'), "the restored filter's name in the window, again")

        # The user changes Bypass while the host is busy, and the host
        # restores the project before it reads the change. The plug-in does
        # not take a change made before the restore, and the check box
        # shows what plays again: first with a project that has Bypass
        # off, then with one that has it on.
        not_applied = "A Bypass change made in Convolver's window before the project was restored was not applied."
        for project_has in (False, True):
            if screen.checked(bypass) != project_has:
                click(bypass)
            plays = '1' if project_has else '0'
            wait_for(lambda plays=plays: one.state('bypass') == plays, f'Bypass {plays} for the project to save')
            one.done('save', 'saved')
            before = log.read_text(encoding='utf-8', errors='replace').count(not_applied) if log.exists() else 0
            one.done('hold', 'held')
            click(bypass)
            wait_for(
                lambda project_has=project_has: screen.checked(bypass) != project_has,
                "the check box to show the user's change while the host is busy",
            )
            one.done('restore', 'restored')
            one.done('go', 'going')
            wait_for(
                lambda before=before: log.read_text(encoding='utf-8', errors='replace').count(not_applied) > before,
                'the log to say that the Bypass change was not applied',
            )
            wait_for(
                lambda project_has=project_has: screen.checked(bypass) == project_has,
                f'the check box to show Bypass {"on" if project_has else "off"} again '
                'after the plug-in did not take a change made before a restore',
            )
            require(one.state('bypass') == plays, 'a Bypass change made before a restore was applied')

        # The host restores the project while the user drags Mix. The drag
        # is over: the slider shows the restored project's Mix under the
        # user's hand, and the rest of the drag and its release change
        # nothing. A Ctrl-click after it is a change like any other, and
        # the only one the host is told of after the restore.
        one.done('set mix 50', 'host-set ')
        wait_for(lambda: screen.along(mix) == 500, lambda: f"Mix's slider at 50: {screen.along(mix)}")
        one.done('save', 'saved')
        left, upper, width, height = pixels(mix)
        middle = upper + height // 2
        before = changes()
        xdo('mousemove', str(left + width // 2), str(middle), 'mousedown', '1')
        for step in range(1, 6):
            xdo('mousemove', str(left + width // 2 + step * width // 20), str(middle))
        wait_for(lambda: 60 < float(one.state('mix')) < 90, lambda: f'a drag to raise Mix: {one.last("state ")}')
        wait_for(lambda: screen.along(mix) > 600, lambda: f"Mix's slider under the drag: {screen.along(mix)}")
        one.done('restore', 'restored')
        wait_for(lambda: one.state('mix') == '50.0', lambda: f'the restored Mix: {one.last("state ")}')
        wait_for(
            lambda: changes() == (before[0] + 1, before[1] + 1),
            lambda: f'the restore to end the open change: {one.last("state ")}',
        )
        wait_for(
            lambda: screen.along(mix) == 500,
            lambda: f"Mix's slider to show the restored Mix under the user's hand, not {screen.along(mix)}",
        )
        for step in range(6, 9):
            xdo('mousemove', str(left + width // 2 + step * width // 20), str(middle))
        xdo('mouseup', '1')
        # What the window sends next is answered after the rest of the
        # drag: the slider then shows that change, wherever the hand left it.
        enter(mix_box, '60')
        wait_for(lambda: one.state('mix') == '60.0', lambda: f'Mix typed after the drag: {one.last("state ")}')
        require(
            changes() == (before[0] + 2, before[1] + 2),
            f'the rest of a drag that a restore overtook changed the restored project: {one.last("state ")}',
        )
        wait_for(
            lambda: screen.along(mix) == 600,
            lambda: f"Mix's slider to follow its box after the drag's release, not {screen.along(mix)}",
        )
        xdo('mousemove', str(left + width // 4), str(middle), 'keydown', 'ctrl', 'click', '1', 'keyup', 'ctrl')
        wait_for(lambda: one.state('mix') == '100.0', lambda: f'Ctrl-click to put Mix back: {one.last("state ")}')
        wait_for(lambda: screen.along(mix) == 1000, lambda: f"Mix's slider at 100: {screen.along(mix)}")
        xdo('mousemove', '5', '5')

        # The user drags the host's window larger, then smaller than the
        # window's least size, which the view corrects.
        for wanted in ((least[0] + 240, least[1] + 80), (200, 100)):
            one.done(f'size {wanted[0]} {wanted[1]}', 'sized ')
            given = tuple(int(n) for n in one.last('sized ').split()[1:3])
            require(given[0] >= least[0] and given[1] >= least[1], f'the view accepted {given}, under its least size')
            wait_for(lambda given=given: fills(area) == given, f"the face's window to become {given}")
        # A host that resizes its window and tells the view nothing: the
        # program takes its size from the host's window all the same.
        if args.face == 'gtk4':
            # Less room than the controls need (the width for 100% on a
            # desktop at 200%, say): the controls keep their least size and
            # the window shows what fits of them. For controls laid out in
            # less, GTK 4.22 writes a warning at every pass, which is what
            # tells here (complaints(), below); the places hold with GTK
            # before 4.22 too.
            def places():
                found = [screen.find(face, BUTTONS, CHOOSE), screen.find(face, CHECKS, 'Bypass')]
                return tuple(screen.box(node, in_window=True) for node in found) if all(found) else None

            roomy = settled(places, 'Choose Filter and Bypass to come to rest at the least size')
            narrow = (least[0] // 3, least[1])
            one.done(f'area {narrow[0]} {narrow[1]}', 'sized ')
            wait_for(lambda: fills(area) == narrow, f"the GTK window to follow the host's to {narrow}")
            cramped = settled(places, 'Choose Filter and Bypass to come to rest in a third of the width')
            require(
                roomy
                and cramped
                and cramped[0] == roomy[0]
                and cramped[1][2:] == roomy[1][2:]
                and cramped[1][0] >= cramped[0][0] + cramped[0][2],
                f'in a third of its least width the GTK window has Choose Filter at {cramped and cramped[0]} and '
                f'Bypass at {cramped and cramped[1]}; with room they are at {roomy and roomy[0]} and '
                f'{roomy and roomy[1]}',
            )
            # During a resize the host can briefly give the window less
            # space than the margins on the column of controls.
            one.done('area 1 1', 'sized ')
            wait_for(lambda: fills(area) == (1, 1), 'the GTK window to fit a single pixel')
        # An odd size: at 200% a toolkit's whole units do not reach it.
        bare = (least[0] + 131, least[1] + 51)
        one.done(f'area {bare[0]} {bare[1]}', 'sized ')
        wait_for(lambda: fills(area) == bare, f"the face's window to follow the host's to {bare}")
        require(screen.find(face, CHECKS, 'Bypass') is not None, 'the controls went with the resize')
        tooltip('after the host resized its window')
        require(not host.complaints(), 'GTK complained of the sizes it was given:\n' + '\n'.join(host.complaints()))

        # The user moves the host's window: nothing tells the plug-in's
        # window, and its tooltips must still follow it.
        user_moves(top, 300, 200)
        tooltip('after the host window moved')

        # The host moves the plug-in's area into another of its windows (a
        # host that docks its plug-in windows does), the window manager
        # frames that one, and the user moves it. None of the windows that
        # were above the plug-in's when it opened is above it now, and the
        # pointer is elsewhere: the face still knows where on the screen
        # its controls are.
        one.done('dock', 'docked')
        top, area = one.windows()
        managed(top)
        user_moves(top, 700, 500)

        def bypass_in_area():
            now = fills(area)
            if not now:
                return False
            left, upper = place_of(area)
            box = pixels(bypass)
            return (
                left <= box[0]
                and box[0] + box[2] <= left + now[0]
                and upper <= box[1]
                and box[1] + box[3] <= upper + now[1]
            )

        wait_for(
            bypass_in_area,
            lambda: (
                'the face to say where Bypass is after the host moved its area to another window and the user '
                f'moved that: it says {pixels(bypass)}, and the area is at {place_of(area)}'
            ),
        )
        tooltip("after the host moved the plug-in's area to another window")

        # A second instance in the same host, with a window of its own.
        (first,) = programs()
        two.say('open')
        wait_for(lambda: len(programs()) == 2 and len(screen.faces()) == 2, "a second instance's window")
        (second,) = set(programs()) - {first}
        other = wait_for(lambda: face_of(second), "the second window's controls")
        require(two.state('filter') == 'No filter loaded', "the second instance shows the first one's filter")
        require(
            screen.find(other, LABELS, 'No filter loaded') is not None, "the second window shows the first's filter"
        )
        # Its controls are offered before the window manager has given the
        # host's new window its place, and before the window has its size
        # in the host's (the view asks for room at a scale above 1): the
        # pointer goes there once both have happened.
        other_top, other_area = two.windows()
        managed(other_top)
        wait_for(
            lambda: fills(other_area) == size,
            lambda: f"the second face's window to fill its area at {size}: it is {fills(other_area)}",
        )
        other_bypass = screen.find(other, CHECKS, 'Bypass')
        clicked = click(other_bypass)
        wait_for(
            lambda: two.state('bypass') == '1',
            lambda: (
                f"a click at {clicked} on the second window's Bypass, which is now at {centre(other_bypass)} "
                f'in an area of {fills(other_area)} at {place_of(other_area)}, '
                f'{"checked" if screen.checked(other_bypass) else "not checked"}'
            ),
        )
        require(one.state('bypass') == '1' and screen.checked(bypass), "the second window's Bypass changed the first")

        # After its dialog closes the window takes the keyboard back with
        # no click, and a host may answer that as it answers a click. Seen
        # in REAPER 7.86 under Openbox: the keyboard was with another
        # window of REAPER's when the dialog had gone, and when the
        # plug-in's window took it REAPER moved it to its own window for
        # the plug-in and from there to that window's keyboard window, so
        # that Space did nothing. The window looks once more, as after a
        # click. The test host's first window is here one that Openbox
        # passes over when it looks for a window to give the keyboard (it
        # is kept out of the taskbar, as REAPER's window for a plug-in
        # is), so that its second has the keyboard when the dialog has gone.
        if args.window_manager == 'openbox':
            (holder,) = geometry(env, area)[1]
            (inside,) = geometry(env, holder[0])[1]
            one.done('tool on', 'tool on')
            xdo('windowactivate', '--sync', str(other_top))
            xdo('windowactivate', '--sync', str(top))
            before = shown('.')
            click(screen.find(face, BUTTONS, CHOOSE))
            for time_round in range(2):
                window = wait_for(
                    lambda before=before: dialog_since(before),
                    f'the file dialog in a host that answers the keyboard coming in, time {time_round + 1}',
                )
                wait_for(lambda window=window: with_keyboard() == str(window), 'the file dialog to get the keyboard')
                if not time_round:
                    # From here on: this host's answer to the click that
                    # opened the dialog comes after the dialog has the
                    # keyboard, and would take it from the dialog.
                    one.done('keys late', 'keys late')
                entered, taken = host.count('keys-entered'), host.count('keys-taken')
                screen.press(dialog_button('Cancel'))
                gone(window, 'after Cancel, in a host that answers the keyboard coming in')
                wait_for(
                    lambda entered=entered, taken=taken: (
                        host.count('keys-entered') > entered and host.count('keys-taken') > taken
                    ),
                    lambda: (
                        'the test host to take the keyboard as it came into its window after the dialog: '
                        f'the X server says window {keyboard_x()}, the host has windows {top} and {other_top}'
                    ),
                )
                wait_for(
                    lambda: keyboard_x() == str(inside[0]),
                    lambda time_round=time_round: (
                        f'the keyboard to come back to the window ({inside[0]}) from a host that took it '
                        f'after the dialog, time {time_round + 1}: the X server says window {keyboard_x()}'
                    ),
                )
                if not time_round:
                    before = shown('.')
                    xdo('key', 'space')
            require(host.count('host-key') == 0, 'a host that takes the keyboard after the dialog got the Space')
            one.done('keys off', 'keys off')
            one.done('tool off', 'tool off')
        # The second window's program crashes while the first is in use:
        # the log says so, the first goes on, and the second reopens.
        # In a host that destroys the window it gave when the window put
        # into it goes (Ardour).
        two.done('adopt', 'adopting')
        os.kill(second, signal.SIGKILL)
        wait_for(lambda: second not in programs(), 'the killed program to be collected')
        wait_for(lambda: logged('was ended by signal 9 (Killed). ' + REOPEN), 'the log line for the killed program')
        # The user goes back to the first window: a window manager may have
        # put the second over its controls.
        xdo('windowactivate', '--sync', str(top))
        click(bypass)
        wait_for(lambda: one.state('bypass') == '0', "a click on the first window's Bypass after the other's crash")
        require(two.state('bypass') == '1', "the first window's Bypass changed the second instance")
        choose(third)
        wait_for(lambda: one.state('filter') == 'hall.wav', "the first window's file dialog after the other's crash")
        # No window comes back by itself, and no program is started for it.
        time.sleep(1.0)
        require(len(screen.faces()) == 1 and programs() == [first], 'the killed window came back by itself')
        # The holder stays in the host's window, empty: a host that takes
        # the first window put into its own as the plug-in's for good
        # (Ardour) keeps its window, for the window to come back in.
        require(holder_alone(two.windows()[1]), "the second instance's area does not hold the empty holder alone")
        require(not two.last('area-destroyed'), "the host destroyed its window when the program's went")
        # And it says, in the window itself, that the window has stopped
        # and what brings it back: the plug-in draws that in the holder.
        stopped = geometry(env, two.windows()[1])[1][0][0]
        wait_for(lambda: colours(stopped) > 1, 'the stopped window to say that it has stopped')
        if args.keep:
            run(
                ['import', '-window', str(stopped), str(Path(args.keep) / f'{kept_as}-stopped.png')],
                env,
            )
        # The user closes and reopens the second plug-in window, in a host
        # that only hides it and tells the view nothing (Ardour): the
        # window comes back.
        two.done('hide', 'hidden')
        time.sleep(0.5)
        require(len(screen.faces()) == 1, 'hiding the host window started a window')
        two.done('show', 'unhidden')
        wait_for(lambda: len(programs()) == 2, 'a program for the reopened second window')
        (second,) = set(programs()) - {first}
        other = wait_for(lambda: face_of(second), "the reopened second window's controls")
        require(fills(two.windows()[1]), 'the window that came back does not fill the holder that stayed')
        wait_for(
            lambda: screen.checked(screen.find(other, CHECKS, 'Bypass')), 'the reopened second window to show Bypass on'
        )
        two.done('remove', 'removed')
        wait_for(lambda: programs() == [first] and len(screen.faces()) == 1, "the second instance's window to go")
        require(not logged('cannot be shown'), 'a window was given up for the whole host')

        # The host closes its window before telling the view: the program
        # goes quietly, and the window opens again when asked.
        lines = log.read_text(encoding='utf-8', errors='replace').count('\n') if log.exists() else 0
        one.done('destroy', 'destroyed')
        wait_for(lambda: not programs(), 'the program to go with the host window')
        require(
            (log.read_text(encoding='utf-8', errors='replace').count('\n') if log.exists() else 0) == lines,
            'the host closing first was logged as a fault',
        )
        # Reopened, and resized by the host straight away, before the
        # program has shown anything: the window takes that size and the
        # view does not ask the host to undo it.
        asked = one.count('asked ')
        given = (size[0] + 100, size[1] + 60)
        one.say(f'attach\nsize {given[0]} {given[1]}')
        wait_for(lambda: one.windows() != (top, area), 'the new host window')
        top, area = one.windows()
        managed(top)
        wait_for(lambda: fills(area) == given, f'the reopened window to be {given}')
        face = wait_for(lambda: (screen.faces() or [None])[0], 'the window after reopening')
        time.sleep(0.6)
        require(one.count('asked ') == asked and fills(area) == given, 'the view asked the host to undo its resize')
        require(screen.find(face, LABELS, 'hall.wav') is not None, 'the reopened window lost the filter')
        require(not screen.checked(screen.find(face, CHECKS, 'Bypass')), 'the reopened window lost Bypass')

        # The desktop's scale changes while the window is closed, and the
        # host keeps the view: the reopened window gets the room its
        # controls need at the new scale, asked for once.
        after = 2.0 if scale < 2 else 1.0
        one.done('remove', 'removed')
        wait_for(lambda: not programs(), 'the program to go with the window')
        one.done(f'area {LEAST[0]} {LEAST[1]}', 'sized ')
        if args.face == 'qt6':
            host.say(f'setenv QT_SCALE_FACTOR {after:g}')
        else:
            host.say(f'setenv GDK_SCALE {after:g}')
            text_resolution(env, 1.0)
        asked = one.count('asked ')
        one.say('attach')
        wait_for(lambda: one.windows() != (top, area), 'the host window at the new scale')
        top, area = one.windows()
        managed(top)
        face = wait_for(lambda: (screen.faces() or [None])[0], 'the window at the new scale')
        needs = (round(LEAST[0] * after), round(LEAST[1] * after))
        resized = wait_for(lambda: fills(area), 'the window at the new scale to fill its area')
        if needs[0] > given[0] or needs[1] > given[1]:
            wait_for(lambda: one.count('asked ') == asked + 1, 'the view to ask for room at the new scale')
            resized = wait_for(
                lambda: (now := fills(area)) and now[0] >= needs[0] and now[1] >= needs[1] and now,
                f'the window to be at least {needs} at scale {after:g}',
            )
        time.sleep(0.5)
        require(one.count('asked ') <= asked + 1, 'the view asked the host for room more than once')
        notes.append(f'Reopened at scale {after:g}: {resized[0]} x {resized[1]} pixels.')
        bypass = screen.find(face, CHECKS, 'Bypass')
        size = resized
        by = after if in_window or not within(screen.box(bypass), *place_of(area)) else 1
        click(bypass, by)
        wait_for(lambda: one.state('bypass') == '1', 'a click on Bypass at the new scale')

        # A host that hides its window and shows it again (Ardour's way of
        # closing it) finds the same window there, from the same program.
        (program,) = programs()
        one.done('hide', 'hidden')
        one.done('show', 'unhidden')
        time.sleep(0.5)
        require(programs() == [program] and len(screen.faces()) == 1, 'hiding and showing changed the program')

        # The program ended from outside: the log says so and how to get
        # the window back, the plug-in goes on, and the window is not
        # started again behind the user's back.
        (program,) = programs()
        os.kill(program, signal.SIGTERM)
        wait_for(lambda: logged('was ended by signal 15 (Terminated). ' + REOPEN), 'the log line')
        wait_for(lambda: program not in programs(), 'the ended program to be collected')
        time.sleep(1.0)
        require(not screen.faces(), 'the window was started again by itself')
        require(one.state('filter') == 'hall.wav' and one.state('bypass') == '1', 'the plug-in lost its state')
        # A host that removes the view and attaches it again on reopening:
        # a new opening.
        require(not programs(), 'a program was left for the stopped window')
        one.say('attach')
        wait_for(lambda: len(programs()) == 1 and screen.faces(), 'the window to come back when reopened')
        face = screen.faces()[0]
        wait_for(lambda: screen.find(face, LABELS, 'hall.wav'), "the filter's name after reopening")

        # A host that takes the view out of a window it keeps: nothing of
        # the plug-in's stays in that window.
        kept = one.windows()[1]
        one.done('release', 'released')
        wait_for(lambda: not programs(), 'the program to go with the view')
        require(geometry(env, kept)[1] == [], "something of the plug-in's stayed in the host's window")
        # Closed by the host in the ordinary way, nothing is left.
        one.done('remove', 'removed')
        wait_for(lambda: not screen.faces(), 'the controls to leave the accessibility list')
        require(host.process.poll() is None, 'the host ended')
        require(not logged('cannot be shown'), 'a window was given up for the whole host')

        # The host is killed with a window open: the window program ends,
        # and nothing of the plug-in's is left on the display.
        one.say('attach')
        wait_for(lambda: len(programs()) == 1 and screen.faces(), 'the window before the host is killed')
        (left,) = programs()
        host.process.kill()
        host.process.wait()
        wait_for(lambda: not Path(f'/proc/{left}').exists(), 'the window program to end with its killed host')
        wait_for(lambda: not screen.faces(), "the killed host's controls to leave the accessibility list")
        killed = True
    finally:
        if sys.exc_info()[0] is not None and args.keep and shutil.which('import'):
            # What was on the screen when a check failed.
            run(['import', '-window', 'root', str(Path(args.keep) / f'{kept_as}-failed.png')], env)
        status = host.stop()
        if log.exists():
            notes.append('Convolver log:\n' + log.read_text(encoding='utf-8', errors='replace'))
        notes.append('Host:\n' + (scratch / 'host.txt').read_text(encoding='utf-8', errors='replace'))
        errors = errors_of(scratch / 'host.txt').read_text(encoding='utf-8', errors='replace')
        if errors.strip():
            notes.append('Errors written by the host and the window programs:\n' + errors)
    require(killed and status == -signal.SIGKILL, f'the host exited with status {status} before the test killed it')


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--host', required=True, help='the test host program (convolver_vst3_x11_host)')
    parser.add_argument('--face', required=True, choices=('qt6', 'gtk4'))
    parser.add_argument('--scale', type=float, default=1.0, help='the desktop scale to imitate')
    parser.add_argument(
        '--dialog',
        choices=('qt', 'gtk3'),
        default='qt',
        help="the file dialog: Qt's own, or GTK's, which Qt shows on a GNOME desktop (needs Qt's gtk3 platform theme)",
    )
    parser.add_argument(
        '--window-manager',
        choices=(*WINDOW_MANAGERS, *WAYLAND_SESSIONS),
        default='openbox',
        help="the window manager: Openbox, GNOME's Mutter (which composes the screen) or KDE's KWin on an X "
        'server, or Mutter or KWin as a Wayland session with its own X server (XWayland)',
    )
    parser.add_argument('--keep', help='a folder for the picture and the accessibility list')
    parser.add_argument(
        '--passed-over',
        choices=('qt6',),
        help='another window program, tried first and made unable to start: the face is started in its place',
    )
    parser.add_argument(
        '--screen-reader',
        action='store_true',
        help='run the Orca screen reader in the session and check what it says when a load finishes',
    )
    args = parser.parse_args()
    if args.keep:
        Path(args.keep).mkdir(parents=True, exist_ok=True)
    launcher = next((path for path in LAUNCHERS if Path(path).exists()), None)
    missing = [
        tool
        for tool in (
            *(
                (WAYLAND_SESSIONS[args.window_manager][0], 'Xwayland')
                if args.window_manager in WAYLAND_SESSIONS
                else ('Xvfb', WINDOW_MANAGERS[args.window_manager][0])
            ),
            'xdotool',
            'xwininfo',
            'xprop',
            'xev',
            'xrdb',
            'dbus-daemon',
            'import',
            'identify',
            'convert',
        )
        if not shutil.which(tool)
    ]
    if missing or not launcher:
        print('faces_test: missing ' + ', '.join(missing + ([] if launcher else ['at-spi-bus-launcher'])))
        return 2

    started = []
    bus = None
    notes = []
    failure = None
    with tempfile.TemporaryDirectory(prefix='convolver-faces-') as folder:
        scratch = Path(folder)
        (scratch / 'home').mkdir()
        (scratch / 'runtime').mkdir(mode=0o700)
        env = {
            key: value
            for key, value in os.environ.items()
            if key in ('PATH', 'LANG', 'LC_ALL', 'LD_LIBRARY_PATH', 'ASAN_OPTIONS', 'UBSAN_OPTIONS')
        }
        env.update(
            HOME=str(scratch / 'home'),
            XDG_RUNTIME_DIR=str(scratch / 'runtime'),
            # Toolkits offer their controls to AT-SPI only when asked or
            # when a screen reader runs; the test asks.
            QT_LINUX_ACCESSIBILITY_ALWAYS_ON='1',
            GTK_A11Y='atspi',
            # The faces link the sanitizers' runtime in a sanitizer build;
            # the toolkits leak by design at exit.
            ASAN_OPTIONS=os.environ.get('ASAN_OPTIONS', 'detect_leaks=0'),
        )
        # The same font on every machine that has it: what "sans" means
        # on an Ubuntu desktop. A renderer's fault can depend on the font
        # (see the leftover check), and CI's machine and a cloud session
        # would otherwise each draw with their own.
        fonts = scratch / 'home' / '.config' / 'fontconfig'
        fonts.mkdir(parents=True)
        (fonts / 'fonts.conf').write_text(
            '<?xml version="1.0"?>\n<!DOCTYPE fontconfig SYSTEM "fonts.dtd">\n<fontconfig>\n'
            + ''.join(
                f'  <alias binding="strong"><family>{family}</family>'
                '<prefer><family>Noto Sans</family></prefer></alias>\n'
                for family in ('sans-serif', 'sans', 'Sans')
            )
            + '</fontconfig>\n',
            encoding='utf-8',
        )
        # A host that brings its own copies of libraries and names their
        # folder to the dynamic linker, as Ardour's bundle does: one of the
        # toolkit's libraries there is no library at all. The window
        # program is started without the host's library settings, and so
        # loads the system's.
        (scratch / 'host-libraries').mkdir()
        for name in ('libQt6Core.so.6', 'libQt6Gui.so.6', 'libQt6Widgets.so.6', 'libgtk-4.so.1'):
            (scratch / 'host-libraries' / name).write_text('Not a library.\n', encoding='utf-8')
        # The host alone is given that folder: the window manager and the
        # desktop's own programs load the same toolkits (Mutter draws its
        # frames with GTK 4).
        host_libraries = os.pathsep.join(
            part for part in (str(scratch / 'host-libraries'), env.get('LD_LIBRARY_PATH')) if part
        )
        if args.dialog == 'gtk3':
            # As on a GNOME desktop: Qt takes the desktop's look and its file dialog from GTK.
            env.update(QT_QPA_PLATFORMTHEME='gtk3')
        whole = max(1, int(args.scale))
        if args.scale != 1:
            # As a desktop sets a scale for each toolkit. GTK scales its X11
            # windows by whole numbers only; the rest of a fractional scale
            # is the text's resolution (text_resolution(), below).
            env.update(QT_SCALE_FACTOR=f'{args.scale:g}', GDK_SCALE=str(whole))
        wayland = args.window_manager in WAYLAND_SESSIONS
        try:
            if not wayland:
                read, write = os.pipe()
                xvfb = subprocess.Popen(
                    # -noreset: the server keeps its resources when its last client goes.
                    [
                        'Xvfb',
                        '-displayfd',
                        str(write),
                        '-screen',
                        '0',
                        f'{SCREEN[0]}x{SCREEN[1]}x24',
                        '-nolisten',
                        'tcp',
                        '-noreset',
                    ],
                    pass_fds=(write,),
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
                started.append(xvfb)
                os.close(write)
                with os.fdopen(read) as number:
                    env['DISPLAY'] = ':' + number.readline().strip()
            # In a process group of its own, with every service it starts
            # for a toolkit: a desktop's file services start helpers that
            # outlive the bus (gvfs's `wsdd`), and one left behind keeps
            # this test's output open, so that CTest waits for it.
            bus = subprocess.Popen(
                ['dbus-daemon', '--session', '--nofork', '--print-address=1'],
                env=env,
                stdout=subprocess.PIPE,
                text=True,
                start_new_session=True,
            )
            started.append(bus)
            env['DBUS_SESSION_BUS_ADDRESS'] = bus.stdout.readline().strip()
            if wayland:
                # The session's one program says which X display and which
                # Wayland display the compositor made, and stays until this
                # test's folder goes.
                said = scratch / 'session'
                first = scratch / 'in-session'
                first.write_text(
                    '#!/bin/sh\n'
                    f'echo "$DISPLAY $WAYLAND_DISPLAY $XAUTHORITY" > "{said}.new" && mv "{said}.new" "{said}"\n'
                    f'while [ -e "{said}" ]; do sleep 0.2; done\n',
                    encoding='utf-8',
                )
                first.chmod(0o755)
                separator = ['--'] if args.window_manager == 'mutter-wayland' else []
                started.append(
                    subprocess.Popen(
                        [*WAYLAND_SESSIONS[args.window_manager], *separator, str(first)],
                        # KWin composes in software where the machine has no
                        # graphics device: with OpenGL there, the X server it
                        # starts ends at once (KWin 5.27, Xwayland 23.2).
                        env=dict(env, KWIN_COMPOSE=os.environ.get('KWIN_COMPOSE', 'Q')),
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                    )
                )
                wait_for(said.exists, f'{args.window_manager} to start its session', limit=30)
                x_display, wayland_display, *authority = said.read_text(encoding='utf-8').split()
                # As the session's programs find it: a host and its window
                # program are told of both displays, and of the file with
                # the X server's key where the compositor made one.
                env.update(DISPLAY=x_display, WAYLAND_DISPLAY=wayland_display, XDG_SESSION_TYPE='wayland')
                if authority:
                    env.update(XAUTHORITY=authority[0])
            else:
                started.append(
                    subprocess.Popen(
                        WINDOW_MANAGERS[args.window_manager],
                        env=env,
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                    )
                )
            started.append(
                subprocess.Popen(
                    [launcher, '--launch-immediately'], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
                )
            )
            if args.face == 'gtk4':
                text_resolution(env, args.scale / whole)
            time.sleep(1.0)
            reader = None
            if args.screen_reader:
                reader = screen_reader(env, scratch)
                started.append(reader)
            announce_frames(env)
            if not wayland:  # A Wayland session starts its program when it is ready.
                window_manager_ready(env)
            os.environ.update(
                {
                    key: env[key]
                    for key in ('DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS', 'XDG_RUNTIME_DIR', 'HOME')
                    if key in env
                }
            )
            check(args, env, scratch, notes, host_libraries)
            if reader:
                # A screen reader says the result of a load when it
                # finishes: its user does not have to go and look. Read
                # once Orca has ended, as it keeps the last of its record
                # back until then.
                listened(env)
                reader.terminate()
                try:
                    reader.wait(timeout=20)
                except subprocess.TimeoutExpired:
                    reader.kill()
                    reader.wait()
                said = spoken(env)
                # A refusal is said whole, in one go: what was refused,
                # which filter is kept, why, the fix and the cause. (With
                # the headline alone a listener had to go and look for
                # the rest.)
                for words in (
                    ('Loaded room.wav.',),
                    (
                        'Problem: Could not load “notes.wav”.',
                        'The filter “room.wav” is still selected.',
                        'cannot read this file',
                        'Fix: ',
                        'Cause: ',
                    ),
                ):
                    require(
                        any(all(part in line for part in words) for line in said),
                        f'the screen reader did not say {" … ".join(words)} in one go; of loads and problems it said:\n'
                        + '\n'.join(line for line in said if 'Loaded' in line or 'Problem' in line),
                    )
                notes.append(
                    'Orca said: ' + ' | '.join(line for line in said if 'Loaded' in line or 'Problem' in line) + '.'
                )
        except Failure as error:
            failure = str(error)
        finally:
            if args.screen_reader and args.keep and (scratch / 'orca.txt').exists():
                Path(args.keep).mkdir(parents=True, exist_ok=True)
                shutil.copy(scratch / 'orca.txt', Path(args.keep) / f'{kept_name(args)}-orca.txt')
            for process in reversed(started):
                process.terminate()
            for process in started:
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:  # noqa: PERF203
                    process.kill()
            if bus:
                # What the session bus started and did not take with it.
                for sent in (signal.SIGTERM, signal.SIGKILL):
                    try:
                        os.killpg(bus.pid, sent)
                    except OSError:
                        # Nothing is left of the group, or it is not ours to end.
                        break
                    time.sleep(0.2)
    record = '\n\n'.join(notes)
    ran = (
        f'{args.face}, scale {args.scale:g}'
        + ('' if args.dialog == 'qt' else f", {args.dialog}'s file dialog")
        + ('' if args.window_manager == 'openbox' else f', under {args.window_manager}')
    )
    if args.keep:
        (Path(args.keep) / f'{kept_name(args)}.txt').write_text(record + '\n', encoding='utf-8')
    if failure:
        print(record)
        print(f'faces_test ({ran}) failed: {failure}')
        return 1
    print(f'faces_test ({ran}) passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
