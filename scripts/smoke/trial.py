#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A trial of the unattended release smoke test (HOST-31), for one run on a Mac.

It asks nothing. It records whether a script can do what the smoke test's
questions ask a person to do:

1. In REAPER, through scripts/reaper/serve.lua (one REAPER, a command at a
   time): a filter rendered at its own rate and compared with the
   command-line tool's render, silence at another rate, the same sound once
   the rate is back, a 96 kHz filter against REAPER's own resampling of the
   clip, the project reopened, the crossover on six outputs, and what
   REAPER's Undo holds after a parameter set from a script.
2. With --window-tool (a Mac): Convolver's window in REAPER captured by its
   window number, read and worked through accessibility (the Show bar, the
   Gain box with real key presses, Gain mode and REAPER's Undo), a
   configuration list chosen through Choose File… and then rendered at
   three rates, and the window resized.
3. With --au-tool too: the Audio Unit's window hosted out of process, as
   GarageBand hosts it, with a filter chosen from the installed examples
   and from a new folder in Downloads.

Everything goes into FOLDER, which the trial makes and which must not exist
yet: trial-results.tsv (one line a finding), the renders, pictures/, trees/
and the Convolver log's new lines. Exit status 0 when the run finished,
whatever it found; 2 when it could not start.

What it leaves alone. REAPER runs with settings of its own, in
FOLDER/reaper-profile, where the installed Convolver.vst3 is the one VST
plug-in it is shown: REAPER's ordinary settings, its recent projects and its
other plug-ins are neither read nor changed. What REAPER asks on a first
start with new settings (which sound device) is answered by its own
button. A key is pressed only while
the host under test is the program in front. When REAPER stops answering,
or a file dialog does not open or stays open after its path was typed, the
trial sends it nothing more, stops it without asking it to save, and runs no further part
in it. The one thing written outside FOLDER is a copy of a filter and the
files it names in a new folder in Downloads, which the Audio Unit part
removes again, file by file, also when the trial is interrupted.
Convolver's own Recent Filters list and Response view choices, which a
filter or a view chosen in the window changes for every host, are put back
as they were once the hosts have stopped, and so are the sample rates of
the Mac's default sound output and input, which REAPER sets to the rate of
what it renders. No picture or accessibility text is taken while a host has
another window open, since a file dialog shows other folders.

    python3 trial.py --package UNZIPPED_PACKAGE --folder NEW_FOLDER [--reaper PROGRAM]
"""

import argparse
import contextlib
import math
import os
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import reaper_check

CLIP = Path('examples/host-audio/transients-48000-stereo.wav')
ECHO = Path('examples/echo-48000-stereo')
ECHO_44 = Path('examples/echo-44100-stereo')
REPEAT = Path('examples/repeat-96000-stereo')
CROSSOVER = Path('examples/first-use/crossover')
CLI = Path('bin/convolver')
FX_NAMES = ('VST3:Convolver', 'VST3: Convolver')
AU_CODES = 'aufx,Conv,CONV'
INSTALLED_EXAMPLES = Path.home() / 'Library/Application Support/Convolver/examples'
SCREENCAPTURE = '/usr/sbin/screencapture'
SIPS = '/usr/bin/sips'
# The settings a check may change, put back before sound is compared again.
SETTINGS = ('Gain', 'Gain mode', 'Mix', 'Bypass')
# Where an installed Convolver.vst3 is, in the order a host looks.
BUNDLES = (
    Path.home() / 'Library/Audio/Plug-Ins/VST3/Convolver.vst3',
    Path('/Library/Audio/Plug-Ins/VST3/Convolver.vst3'),
    Path.home() / '.vst3/Convolver.vst3',
    Path('/usr/local/lib/vst3/Convolver.vst3'),
    Path('/usr/lib/vst3/Convolver.vst3'),
)
# REAPER's vstfullstate: what a new installation holds (837, seen with
# 7.86) and the two values REAPER adds once it has put its usual plug-in
# folders in the path: 8192 (seen on Linux) and 32768 (on macOS).
VST_SETTINGS = 837 | 8192 | 32768
# The files Convolver's window keeps for every host: the Recent Filters list
# and the Response view's choices and size.
WINDOW_SETTINGS = ('recent-filters.txt', 'response-view.txt')
# window_tool's exit status when another program is in front: it sent no key.
NOT_IN_FRONT = 4
# The window level of a program's alerts and modal panels on a Mac (its
# main window is at 0, floating windows at 1 to 3).
ALERT_LEVEL = 8
# Seconds a file dialog is waited for, and the size in points from which
# another window of the host counts as one.
DIALOG_WAIT = 12
DIALOG_SIZE = (300, 200)
# window_tool's exit status when no window asks what `answer` was given.
NOT_ASKED = 3
# What REAPER asks on a first start with new settings, by words of the
# question, and the answer that lets it go on to the script: asked which
# sound device to use, it is left with none chosen.
FIRST_START = (('You have not yet selected an audio device', 'No'),)
# What the copy in Downloads may hold: an example is a few small files.
COPY_FILES, COPY_BYTES = 32, 64 << 20


def convolver_log():
    given = os.environ.get('CONVOLVER_LOG')
    return Path(given) if given else reaper_check.LOG


class Results:
    """trial-results.tsv: one line a finding, written as it happens."""

    def __init__(self, path):
        self.path = path
        self.counts = {}

    def add(self, key, result, detail=''):
        detail = ' '.join(str(detail).split())
        self.counts[result] = self.counts.get(result, 0) + 1
        print(f'{result.upper():5} {key}: {detail}'[:400], flush=True)
        with self.path.open('a', encoding='utf-8') as file:
            file.write(f'{key}\t{result}\t{detail}\n')
        return result != 'fail'

    def check(self, key, passed, detail=''):
        return self.add(key, 'pass' if passed else 'fail', detail)


class RefusedError(Exception):
    """REAPER's script answered a command with an error."""


class StoppedError(Exception):
    """REAPER gave no answer in time, or exited: nothing more is asked of it."""


class NotInFrontError(Exception):
    """Another program was in front when a key was to be pressed: none was."""


def window_settings_files():
    """Where Convolver keeps WINDOW_SETTINGS: beside the log that
    CONVOLVER_LOG names, and otherwise in Application Support on macOS and
    in the state folder elsewhere. All of them, since a host that macOS
    starts for a plug-in (an Audio Unit out of process) does not see this
    program's CONVOLVER_LOG."""
    state = os.environ.get('XDG_STATE_HOME') or Path.home() / '.local/state'
    folders = [convolver_log().parent, Path.home() / 'Library/Application Support/Convolver', Path(state) / 'convolver']
    return [folder / name for folder in dict.fromkeys(folders) for name in WINDOW_SETTINGS]


class KeptSettings:
    """Convolver's own per-user files as they were before the trial, to put
    back after it: a filter chosen in the window joins the Recent Filters
    list, which every host shares, and a view or a size is remembered."""

    def __init__(self):
        self.before = {}
        for path in window_settings_files():
            now = self.read(path)
            if now is not False:
                self.before[path] = now

    @staticmethod
    def read(path):
        """The file's bytes, None when there is none, False when it cannot be read."""
        try:
            return path.read_bytes()
        except FileNotFoundError:
            return None
        except OSError:
            return False

    def restore(self):
        """Puts each file back: (the names of those that had changed, what
        could not be put back). One that fails does not keep the rest from
        being put back."""
        changed, failed = [], []
        for path, before in self.before.items():
            now = self.read(path)
            if now is False or now == before:
                continue  # Not readable now, so not touched; or as it was.
            partial = path.with_name(path.name + '.trial-restore')
            try:
                if before is None:
                    path.unlink()
                else:
                    partial.write_bytes(before)
                    partial.replace(path)
                changed.append(str(path))
            except OSError as error:
                failed.append(f'{path}: {error}')
                with contextlib.suppress(OSError):
                    partial.unlink()
        return changed, failed


class KeptSound:
    """The sample rates of the Mac's default sound output and input as they
    were before the trial, to put back after it: REAPER sets its sound
    device to the rate of the project it plays or renders, and macOS keeps
    that rate for every program after REAPER has quit. Read and set through
    window_tool; without it (Linux) there is nothing to keep."""

    def __init__(self, tool):
        self.tool = tool
        self.before = self.read()

    def read(self):
        """{device number: (output or input, rate in Hz, name)}."""
        devices = {}
        if self.tool:
            status, text = run([self.tool, 'sound'], timeout=30)
            for line in text.splitlines() if status == 0 else ():
                fields = line.split('\t')
                if len(fields) >= 4:
                    devices[fields[1]] = (fields[0], fields[2], fields[3])
        return devices

    def said(self):
        return '; '.join(f'{role} "{name}" at {rate} Hz' for role, rate, name in self.before.values()) or 'not read'

    def restore(self):
        """Puts back each rate that changed: (what was put back, what could not be)."""
        now, changed, failed = self.read(), [], []
        for device, (_, rate, name) in self.before.items():
            if now.get(device, ('', '', ''))[1] == rate:
                continue
            status, text = run([self.tool, 'sound-rate', device, rate], timeout=30)
            (changed if status == 0 else failed).append(f'"{name}" to {rate} Hz ({text.strip()})')
        return changed, failed


def private_profile(folder, settings=()):
    """Settings of REAPER's own for this run, in a new folder: (its
    reaper.ini, the bundle REAPER is shown or None). The one folder REAPER
    scans for VST plug-ins holds a link to the installed Convolver.vst3, so
    that it loads the installed plug-in and looks at no other. `settings`
    are further KEY=VALUE lines (a sound device for a machine without one)."""
    profile = folder / 'reaper-profile'
    plug_ins = profile / 'vst3'
    plug_ins.mkdir(parents=True)
    bundle = next((path for path in BUNDLES if path.exists()), None)
    if bundle:
        (plug_ins / bundle.name).symlink_to(bundle, target_is_directory=True)
    # REAPER names the setting by processor; the others are ignored.
    lines = [f'{key}={plug_ins}' for key in ('vstpath', 'vstpath64', 'vstpath_arm64')]
    # REAPER adds its usual plug-in folders to a path it has not yet added
    # them to, and would then scan every plug-in in them: this says it has.
    lines.append(f'vstfullstate={VST_SETTINGS}')
    # No look on the network for a newer REAPER, which can end in a dialog.
    lines.append('verchk=0')
    ini = profile / 'reaper.ini'
    ini.write_text('\n'.join(['[REAPER]', *lines, *settings]) + '\n', encoding='utf-8')
    return ini, bundle


class Session:
    """One REAPER process running serve.lua, which does a command at a time."""

    # Seconds between looks at what REAPER asks while it starts.
    look = 3

    def __init__(self, reaper, folder, name='serve', arguments=('-new',), profile=None, *, started=True):
        self.folder = folder
        self.command = folder / f'{name}-command.txt'
        self.answer = folder / f'{name}-answer.txt'
        self.project = folder / f'{name}-at-quit.rpp'
        config = {
            'results': str(folder / f'{name}-results.txt'),
            'command': str(self.command),
            'answer': str(self.answer),
            'project': str(self.project),
        }
        script = folder / f'{name}.lua'
        parts = (reaper_check.lua_config(config), reaper_check.lua_text('common'), reaper_check.lua_text('serve'))
        script.write_text('-- SPDX-License-Identifier: GPL-2.0-or-later\n' + '\n'.join(parts), encoding='utf-8')
        for stale in (self.command, self.answer):
            stale.unlink(missing_ok=True)
        self.number = 0
        self.log = (folder / f'reaper-{name}.log').open('wb')
        # What REAPER says while it starts, for when it does not get as far as the script.
        self.splash = folder / f'reaper-{name}-start.log'
        self.process = subprocess.Popen(
            [
                reaper,
                *(['-cfgfile', str(profile)] if profile else []),
                '-newinst',
                '-nosplash',
                '-splashlog',
                str(self.splash),
                '-ignoreerrors',
                *map(str, arguments),
                str(script),
            ],
            stdout=self.log,
            stderr=subprocess.STDOUT,
            stdin=subprocess.DEVNULL,
        )
        if started:
            try:
                self.started()
            except BaseException:
                # Not started, or interrupted (Control-C, a signal) while starting: not left running.
                self.close(ask=False)
                raise

    def started(self, timeout=90, meanwhile=None):
        """Waits for the script's first answer, calling `meanwhile` every
        few seconds until it comes. The caller stops REAPER (close) when
        this raises."""
        self.wait(0, timeout, meanwhile)

    def last_start_message(self):
        try:
            lines = self.splash.read_text(encoding='utf-8', errors='replace').strip().splitlines()
        except OSError:
            return 'REAPER wrote no start-up messages'
        return (
            f'the last of its {len(lines)} start-up message(s): {lines[-1][:200]!r}' if lines else 'no start-up message'
        )

    def wait(self, number, timeout, meanwhile=None):
        end = time.monotonic() + timeout
        look = time.monotonic() + self.look
        while time.monotonic() < end:
            try:
                fields = self.answer.read_text(encoding='utf-8').rstrip('\n').split('\t')
            except FileNotFoundError:
                fields = []
            if fields and fields[0] == str(number):
                values = [reaper_check.unescape(field) for field in fields[2:]]
                if fields[1] != 'ok':
                    raise RefusedError('; '.join(values))
                return values
            if self.process.poll() is not None:
                raise StoppedError(f'REAPER exited (status {self.process.returncode}) before answering')
            if meanwhile and time.monotonic() >= look:
                meanwhile()
                look = time.monotonic() + self.look
            time.sleep(0.05)
        raise StoppedError(f'no answer within {timeout} s: REAPER did not run the script, or stopped at a dialog')

    def call(self, verb, *arguments, timeout=30):
        self.number += 1
        fields = [str(self.number), verb, *(str(argument) for argument in arguments)]
        escaped = [
            f.replace('\\', '\\\\').replace('\t', '\\t').replace('\n', '\\n').replace('\r', '\\r') for f in fields
        ]
        partial = self.command.with_suffix('.partial')
        partial.write_text('\t'.join(escaped) + '\n', encoding='utf-8')
        partial.replace(self.command)
        return self.wait(self.number, timeout)

    def values(self, verb, *arguments, timeout=30):
        """An answer of NAME=VALUE fields as a dictionary."""
        return dict(field.split('=', 1) for field in self.call(verb, *arguments, timeout=timeout) if '=' in field)

    def settled(self, track, timeout=20):
        """Status once it is past "No filter" and any waiting text."""
        end = time.monotonic() + timeout
        text = ''
        while time.monotonic() < end:
            text = self.call('status', track)[0]
            if not text.startswith('No filter') and 'aiting' not in text:
                return text
            time.sleep(0.2)
        return text

    def close(self, *, ask=True):
        """Has REAPER save its project and quit (`ask`), stops it if it does
        not, and says whether it quit when asked."""
        quit_by_itself = False
        try:
            if ask and self.process.poll() is None:
                self.call('save', self.project)
                self.call('quit')
                self.process.wait(timeout=30)
                quit_by_itself = True
        except (RefusedError, StoppedError, subprocess.TimeoutExpired):
            pass
        finally:
            if self.process.poll() is None:
                self.process.terminate()
                try:
                    self.process.wait(timeout=15)
                except subprocess.TimeoutExpired:
                    self.process.kill()
                    self.process.wait()
            self.log.close()
        return quit_by_itself


def wav_peaks(path):
    """(rate, channels, frames, [peak of each channel]) of a PCM or float WAV."""
    data = Path(path).read_bytes()
    if data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        raise ValueError(f'{path} is not a RIFF WAVE file')
    position, form, samples = 12, None, None
    while position + 8 <= len(data):
        name, size = data[position : position + 4], struct.unpack_from('<I', data, position + 4)[0]
        body = data[position + 8 : position + 8 + size]
        if name == b'fmt ':
            tag, channels, rate, _, _, bits = struct.unpack_from('<HHIIHH', body)
            if tag == 0xFFFE:
                tag = struct.unpack_from('<H', body, 24)[0]
            form = (tag, channels, rate, bits)
        elif name == b'data':
            samples = body
        position += 8 + size + (size & 1)
    if form is None or samples is None:
        raise ValueError(f'{path} has no format or no samples')
    tag, channels, rate, bits = form
    width = bits // 8
    frames = len(samples) // (width * channels)
    peaks = []
    for channel in range(channels):
        column = b''.join(
            samples[offset : offset + width]
            for offset in range(channel * width, frames * channels * width, channels * width)
        )
        if tag == 3 and width == 4:
            values = struct.unpack(f'<{frames}f', column)
            peak = max(map(abs, values), default=0.0)
        elif tag == 1 and width in (2, 3, 4):
            scale = float(1 << (bits - 1))
            if width == 3:
                peak = max(
                    (abs(int.from_bytes(column[i : i + 3], 'little', signed=True)) for i in range(0, len(column), 3)),
                    default=0,
                )
            else:
                values = struct.unpack(f'<{frames}{"h" if width == 2 else "i"}', column)
                peak = max(map(abs, values), default=0)
            peak /= scale
        else:
            raise ValueError(f'{path}: format {tag} with {bits} bits is not read here')
        peaks.append(peak)
    return rate, channels, frames, peaks


def decibels(value):
    return f'{20 * math.log10(value):.1f} dB' if value > 0 else 'silent'


def run(command, timeout=120):
    """(exit status, output) of a program; 127 with the reason when it cannot be started."""
    try:
        finished = subprocess.run(list(map(str, command)), capture_output=True, text=True, check=False, timeout=timeout)
    except OSError as error:
        return 127, f'{command[0]} did not start: {error}'
    except subprocess.TimeoutExpired:
        return 124, f'{command[0]} did not finish within {timeout} s'
    return finished.returncode, (finished.stdout + finished.stderr).strip()


def filter_files(source):
    """A configuration file and the files beside it that it names on a line
    of their own (its impulse responses): what a copy of the filter needs,
    and nothing else that happens to be in its folder."""
    named = {line.strip() for line in source.read_text(encoding='utf-8', errors='replace').splitlines()}
    beside = [
        item
        for item in sorted(source.parent.iterdir())
        if item != source and item.name in named and item.is_file() and not item.is_symlink()
    ]
    return [source, *beside]


def remove_if_empty(folder):
    """Removes a folder that holds nothing; says why when it could not."""
    try:
        folder.rmdir()
    except FileNotFoundError:
        return None
    except OSError as error:
        return str(error)
    return None


def preset_of(example):
    return example / f'{example.name}.vstpreset'


class Window:
    """A host's windows through window_tool: pictures, accessibility, keys."""

    def __init__(self, tool, pid, results, folder, prefix, *, own_dialogs=True, all_pictures=False):
        self.program, self.pid, self.results, self.folder, self.prefix = tool, pid, results, folder, prefix
        # Pictures of file dialogs too: they show whichever folder the dialog
        # opened at and Finder's sidebar, so only a test machine takes them.
        self.all_pictures = all_pictures
        # Whether a file dialog is a window of the host itself (REAPER), where
        # it can be seen before a path is typed; a unit hosted in another
        # process shows its dialog from there.
        self.own_dialogs = own_dialogs
        # The host's windows from before it showed Convolver's.
        self.known = {}

    def tool(self, *arguments, timeout=60):
        status, text = run([self.program, *arguments], timeout=timeout)
        if status == NOT_IN_FRONT:
            raise NotInFrontError(text)
        return status, text

    def numbers(self):
        """The host's windows as window_tool lists them: {number: fields}."""
        status, text = self.tool('windows', self.pid)
        found = {}
        if status == 0:
            for line in text.splitlines():
                fields = line.split('\t')
                if len(fields) >= 4 and fields[0].isdigit():
                    found[fields[0]] = fields
        return found

    def shown(self):
        """The number of the largest window on screen that the host has
        gained since `known`, below the level of its alerts: Convolver's,
        whichever number it has now (a host that closes it on Escape gives it
        a new one when it reopens). REAPER on a Mac floats a plug-in's window
        one level above its main window."""
        best, area = None, 0
        for number, fields in self.numbers().items():
            try:
                width, height = (int(value) for value in fields[3].split(',')[2:4])
            except ValueError:
                continue
            below_alerts = fields[1].isdigit() and int(fields[1]) < ALERT_LEVEL
            new = number not in self.known and below_alerts and fields[2] == 'on-screen'
            if new and width * height > area:
                best, area = number, width * height
        return best

    def others(self):
        """The windows the host has on screen since `known` besides
        Convolver's, of a dialog's size or more: a file dialog, which shows
        other folders, or a question of the host's."""
        own, found = self.shown(), []
        for number, fields in self.numbers().items():
            if number == own or number in self.known or fields[2] != 'on-screen':
                continue
            try:
                width, height = (int(value) for value in fields[3].split(',')[2:4])
            except ValueError:
                continue
            if width >= DIALOG_SIZE[0] and height >= DIALOG_SIZE[1]:
                found.append(fields)
        return found

    def alone(self, key):
        """Whether Convolver's window can be shown: not while the host has
        another window open over it (unless --all-pictures)."""
        others = [] if self.all_pictures else self.others()
        if others:
            self.results.add(
                f'{self.prefix}.{key}',
                'fail',
                f'not taken: the host has another window open, which may show other folders: {others}',
            )
        return not others

    def picture(self, name, number=None):
        """A picture of the host's window `number`, by default Convolver's."""
        if number is None and not self.alone(f'picture.{name}'):
            return False
        number = number or self.shown()
        if number is None:
            return self.results.add(f'{self.prefix}.picture.{name}', 'fail', 'the host shows no window to take')
        pictures = self.folder / 'pictures'
        pictures.mkdir(exist_ok=True)
        path = pictures / f'{self.prefix}-{name}.png'
        status, text = run([SCREENCAPTURE, '-x', '-o', '-l', number, path])
        size = path.stat().st_size if path.exists() else 0
        detail = f'{path.name}: {size} bytes'
        if size:
            _, sips = run([SIPS, '-g', 'pixelWidth', '-g', 'pixelHeight', path])
            detail += ', ' + ' '.join(sips.split()[-4:])
        return self.results.check(
            f'{self.prefix}.picture.{name}', status == 0 and size > 0, detail + (f'; {text}' if text else '')
        )

    def new_pictures(self, before, name):
        """A picture of each window the host has gained since `before`."""
        for index, number in enumerate(number for number in self.numbers() if number not in before):
            self.picture(f'{name}-{index + 1}', number)

    def tree(self, name, title='Convolver'):
        if title == 'Convolver' and not self.alone(f'tree.{name}'):
            return ''
        trees = self.folder / 'trees'
        trees.mkdir(exist_ok=True)
        status, text = self.tool('tree', self.pid, title)
        (trees / f'{self.prefix}-{name}.txt').write_text(text + '\n', encoding='utf-8')
        lines = text.count('\n') + 1 if text else 0
        self.results.check(
            f'{self.prefix}.tree.{name}', status == 0 and lines > 5, f'{lines} lines in trees/{self.prefix}-{name}.txt'
        )
        return text

    def act(self, key, *arguments):
        status, text = self.tool(*arguments)
        self.results.check(f'{self.prefix}.{key}', status == 0, text or 'done')
        return status == 0

    def value(self, label):
        status, text = self.tool('value', self.pid, label)
        return text.strip() if status == 0 else f'(not read: {text})'

    def views(self):
        """Each view of the Show bar, chosen through accessibility."""
        for view in ('Speakers', 'Details', 'Response'):
            names = (view, 'Outputs') if view == 'Speakers' else (view,)
            if self.act(f'show.{view}', 'choose', self.pid, 'Show', *names):
                time.sleep(1.5)
                self.picture(f'show-{view.lower()}')
                self.tree(f'show-{view.lower()}')

    def choose_file(self, key, path):
        """Choose Filter > Choose File…, then the path typed into the dialog."""
        before = self.numbers()
        if not self.act(f'{key}.menu', 'choose', self.pid, 'Choose Filter', 'Choose File…', 'Choose File...'):
            return False
        # The dialog can take a while to come up (a first one, network folders).
        end = time.monotonic() + DIALOG_WAIT
        opened = []
        while not opened and time.monotonic() < end:
            time.sleep(0.5)
            opened = [number for number in self.numbers() if number not in before]
        time.sleep(1.5)
        if self.all_pictures:
            self.new_pictures(before, f'{key}-dialog')
        if self.own_dialogs and not self.results.check(
            f'{self.prefix}.{key}.dialog', bool(opened), f'{len(opened)} new window(s) within {DIALOG_WAIT} s'
        ):
            # Typed without a dialog, the path would go to the host as shortcuts; and one may yet
            # open, over whatever is asked of the host next.
            raise StoppedError(f'Choose File… was chosen and no dialog was seen within {DIALOG_WAIT} s')
        try:
            typed = self.act(f'{key}.path', 'path', self.pid, path)
        except NotInFrontError as error:
            # The dialog is open and something else is in front: nothing more is typed or asked.
            raise StoppedError(f'a file dialog was open when another program came to the front: {error}') from error
        time.sleep(3.0)
        left = [
            fields for number, fields in self.numbers().items() if number not in before and fields[2] == 'on-screen'
        ]
        self.results.check(f'{self.prefix}.{key}.dialog-closed', not left, f'{len(left)} window(s) still open: {left}')
        if left:
            # What is on screen is not what the path was typed for: no more keys, and no more of this host.
            if self.all_pictures:
                self.new_pictures(before, f'{key}-left-open')
            raise StoppedError(f'a window stayed open after the path was typed: {left}')
        return typed

    def gain_keys(self, gain, after_second_escape=None):
        """The Gain box: Return sets what was typed, Escape puts the old value
        back, and a second Escape is the host's to answer. `gain` reads the
        gain where the host keeps it."""
        results, prefix, pid = self.results, self.prefix, self.pid
        results.add(f'{prefix}.keys.before', 'info', f'box {self.value("Gain (dB)")!r}, host {gain()!r}')
        if not self.act('keys.focus', 'focus', pid, 'Gain (dB)'):
            return
        self.act('keys.type-12', 'type', pid, '-12')
        self.act('keys.return', 'key', pid, 'return')
        time.sleep(0.8)
        results.check(
            f'{prefix}.keys.return-sets',
            gain().startswith('-12') and self.value('Gain (dB)').startswith('-12'),
            f'after -12 and Return the box holds {self.value("Gain (dB)")!r} and the host reads {gain()!r}',
        )
        self.act('keys.focus-again', 'focus', pid, 'Gain (dB)')
        self.act('keys.type-3', 'type', pid, '-3')
        time.sleep(0.3)
        pending = self.value('Gain (dB)')
        self.act('keys.escape', 'key', pid, 'escape')
        time.sleep(0.8)
        results.check(
            f'{prefix}.keys.escape-restores',
            gain().startswith('-12') and self.value('Gain (dB)').startswith('-12'),
            f'the box held {pending!r}; after Escape it holds {self.value("Gain (dB)")!r}, the host reads {gain()!r}',
        )
        self.act('keys.escape-again', 'key', pid, 'escape')
        time.sleep(0.8)
        if after_second_escape:
            results.add(f'{prefix}.keys.second-escape', 'info', after_second_escape())


class Trial:
    def __init__(self, args):
        self.package = Path(args.package).resolve() if args.package else None
        self.folder = Path(args.folder).resolve()
        self.reaper = None if args.skip_reaper else reaper_check.find_reaper(args.reaper)
        self.window_tool = args.window_tool
        self.au_tool = args.au_tool
        self.au_filter = Path(args.au_filter).resolve() if args.au_filter else None
        self.all_pictures = args.all_pictures
        self.reaper_settings = tuple(args.reaper_setting)
        self.said = set()
        self.results = Results(self.folder / 'trial-results.tsv')
        self.cli = self.package / CLI if self.package else None
        self.session = None

    # -- helpers ---------------------------------------------------------

    def render(self, name, rate, channels=2):
        written = self.session.call('render', self.folder, name, rate, channels, timeout=120)[0]
        return self.folder / f'{name}.wav' if written == 'yes' else None

    def expected(self, name, filter_file, source):
        """The command-line tool's render of `source` through `filter_file`."""
        if source is None:
            return 'REAPER wrote no render of the clip alone'
        output = self.folder / f'{name}.wav'
        status, text = run([self.cli, '--filter', filter_file, '--input', source, '--output', output])
        return output if status == 0 else text

    def matches(self, key, render, expected, what):
        if render is None:
            return self.results.add(key, 'fail', f'{what}: REAPER wrote no render')
        if not isinstance(expected, Path):
            return self.results.add(key, 'fail', f'{what}: nothing to compare with: {expected}')
        outcome = reaper_check.compare(self.cli, render, expected)
        return self.results.check(key, outcome['match'], f'{what}: {outcome["output"]}')

    def silent(self, key, wet, dry, what):
        if not (wet and dry):
            return self.results.add(key, 'fail', f'{what}: REAPER wrote no render')
        wet_peak, dry_peak = max(wav_peaks(wet)[3]), max(wav_peaks(dry)[3])
        return self.results.check(
            key,
            wet_peak == 0 and dry_peak > 0,
            f"{what}: the render's peak is {decibels(wet_peak)} (the clip alone {decibels(dry_peak)})",
        )

    def wet_and_dry(self, track, name, rate):
        """REAPER's render with Convolver, then with REAPER's own switch for
        the effect off: the clip as REAPER resamples it to `rate`."""
        wet = self.render(f'{name}-wet', rate)
        self.session.call('enable', track, 0)
        dry = self.render(f'{name}-dry', rate)
        self.session.call('enable', track, 1)
        return wet, dry

    def new_track(self, channels=2):
        session = self.session
        session.call('new', 48000)
        track = session.call('track', self.package / CLIP, channels)[0]
        name, kind, count = session.call('fx', track, *FX_NAMES)
        return track, f'{name} ({kind}), {count} parameters'

    def restore(self, track, settings):
        for name in SETTINGS:
            if name in settings:
                self.session.call('set', track, name, settings[name].rsplit('|', 1)[1])

    # -- part 1: sound and state through REAPER's scripting --------------

    def facts(self):
        info = self.session.values('info')
        self.results.add('reaper.version', 'info', f'{info.get("reaper")} on {info.get("os")}')
        self.results.add(
            'reaper.device',
            'info',
            f'{info.get("device_rate")} Hz, block {info.get("device_block")}, output {info.get("device_output")}',
        )

    def rates(self):
        """One filter at its own rate, at another and back; a 96 kHz filter
        against REAPER's resampling of the 48 kHz clip; the project reopened."""
        results, session, clip = self.results, self.session, self.package / CLIP
        track, plug_in = self.new_track()
        results.add('rates.plug-in', 'info', plug_in)
        applied = session.call('preset', track, self.package / preset_of(ECHO))[0]
        text = session.settled(track)
        results.check(
            'rates.loaded',
            applied == 'true' and text.startswith('Filter loaded'),
            f'preset applied {applied}; Status: {text}',
        )
        wet48 = self.render('rates-48000-wet', 48000)
        self.matches(
            'rates.48000',
            wet48,
            self.expected('rates-48000-expected', self.package / ECHO / 'filter.cfg', clip),
            'echo at 48 kHz',
        )
        wet96, dry96 = self.wet_and_dry(track, 'rates-96000', 96000)
        self.silent('rates.96000-silent', wet96, dry96, 'the 48 kHz echo in a 96 kHz render')
        results.add('rates.96000-status', 'info', session.call('status', track)[0])
        self.matches('rates.48000-again', self.render('rates-48000-again', 48000), wet48, 'echo again at 48 kHz')
        project = self.folder / 'rates.rpp'
        saved = session.call('save', project)[0]

        applied = session.call('preset', track, self.package / preset_of(REPEAT))[0]
        results.add(
            'rates.repeat-status',
            'info',
            f'preset applied {applied}; Status at 48 kHz: {session.call("status", track)[0]}',
        )
        wet, dry = self.wet_and_dry(track, 'rates-repeat-96000', 96000)
        self.matches(
            'rates.repeat-96000',
            wet,
            self.expected('rates-repeat-96000-expected', self.package / REPEAT / 'filter.cfg', dry),
            "repeat at 96 kHz, against REAPER's own resampling of the clip",
        )

        opened = session.call('open', project, timeout=60)
        text = session.settled(track)
        results.check(
            'rates.reopened',
            saved == 'yes' and text.startswith('Filter loaded'),
            f'{opened[0]}: {opened[1]} track(s); Status: {text}',
        )
        self.matches(
            'rates.reopened-48000',
            self.render('rates-reopened-48000', 48000),
            wet48,
            'echo at 48 kHz from the reopened project',
        )

    def six_outputs(self):
        results, session = self.results, self.session
        track, _ = self.new_track(6)
        applied = session.call('preset', track, self.package / CROSSOVER / 'first-use-crossover.vstpreset')[0]
        text = session.settled(track)
        results.check(
            'six.loaded', applied == 'true' and '2 in, 6 out' in text, f'preset applied {applied}; Status: {text}'
        )
        wet = self.render('six-wet', 48000, 6)
        self.matches(
            'six.render',
            wet,
            self.expected('six-expected', self.package / CROSSOVER / 'filter.cfg', self.package / CLIP),
            'the crossover on six outputs',
        )
        if wet:
            results.add('six.peaks', 'info', ', '.join(decibels(peak) for peak in wav_peaks(wet)[3]))

    def undo_from_script(self):
        """What REAPER's Undo holds after its own parameter calls (the route
        automation and its generic controls take), for comparison with a
        choice made in Convolver's window."""
        results, session = self.results, self.session
        track, _ = self.new_track()
        session.call('preset', track, self.package / preset_of(ECHO))
        text = session.settled(track)
        results.check('echo.loaded', text.startswith('Filter loaded'), text)
        before = session.values('parameters', track)
        results.add('parameters', 'info', '; '.join(f'{name}={value}' for name, value in before.items()))
        offered = session.call('undo_name')[0]
        shown = session.call('set', track, 'Gain', 0.25)[0]
        then = session.call('undo_name')[0]
        if then == offered:
            # Undo now would take back an earlier step (the preset or the plug-in itself).
            results.add(
                'undo.script-gain',
                'info',
                f'Gain {before.get("Gain")} set to {shown} by a script; REAPER added no Undo step '
                f'(it still offers {offered!r})',
            )
        else:
            undone = session.call('undo')[0]
            after = session.values('parameters', track)
            results.add(
                'undo.script-gain',
                'info',
                f'Gain {before.get("Gain")} set to {shown} by a script; Undo offered {then!r} (before: {offered!r}), '
                f'returned {undone}, Gain then {after.get("Gain")}',
            )
        self.restore(track, before)
        session.call('play', 3)
        time.sleep(3.2)
        played = session.values('stop')
        peak = max((float(value) for value in played.get('master', '0').split(',')), default=0.0)
        results.check('play.echo', peak > 0.001, f'three seconds played: {played}')
        return track, before

    # -- part 2: Convolver's window in REAPER, on a Mac --------------------

    def window(self, track, settings):
        results, session = self.results, self.session
        window = Window(
            self.window_tool, session.process.pid, results, self.folder, 'window', all_pictures=self.all_pictures
        )
        _, text = window.tool('permissions')
        results.add('window.permissions', 'info', text)
        before = window.numbers()
        session.call('show', track, 1)
        time.sleep(2.5)
        after = window.numbers()
        new = [number for number in after if number not in before]
        results.check(
            'window.found',
            len(new) >= 1,
            f'{len(before)} REAPER window(s) before; new: {[after[number] for number in new]}',
        )
        if not new:
            results.add('window.all', 'info', ' | '.join(' '.join(fields) for fields in after.values()))
            return
        window.known = before
        window.picture('opened')
        window.tree('opened')
        window.views()

        def gain():
            return session.values('parameters', track).get('Gain', '')

        def open_now():
            shown = repr(session.call('shown', track))
            session.call('show', track, 1)
            time.sleep(1.5)
            offered = session.call('undo_name')[0]
            return f'after a second Escape REAPER says of the window: {shown}; Undo offers {offered!r}'

        window.gain_keys(gain, open_now)

        # Gain mode chosen in the window, then REAPER's Undo, a step at a time (E3).
        def tracked():
            return {name: value for name, value in session.values('parameters', track).items() if name in SETTINGS}

        base = session.call('undo_name')[0]
        results.add('window.mode.before', 'info', f'{tracked()}; Undo offers {base!r}')
        chosen = 0
        for mode in ('Auto (Estimated)', 'Manual'):
            if window.act(f'mode.choose.{mode}', 'choose', session.process.pid, 'Gain mode', mode):
                chosen += 1
                time.sleep(1.0)
                results.add(
                    f'window.mode.after.{mode}', 'info', f'{tracked()}; Undo offers {session.call("undo_name")[0]!r}'
                )
        window.picture('after-gain-mode')
        for step in range(1, chosen + 1):
            offered = session.call('undo_name')[0]
            if offered == base:
                results.add(
                    f'window.mode.undo.{step}', 'info', f'stopped: Undo offers {offered!r}, as before the choices'
                )
                break
            session.call('undo')
            time.sleep(0.8)
            results.add(f'window.mode.undo.{step}', 'info', f'undid {offered!r}: {tracked()}')
        self.restore(track, settings)

        # A filter for another rate, by preset: what the window then shows.
        applied = session.call('preset', track, self.package / preset_of(ECHO_44))[0]
        time.sleep(2.0)
        results.add(
            'window.wrong-rate', 'info', f'preset applied {applied}; Status: {session.call("status", track)[0]}'
        )
        window.picture('wrong-rate')
        window.tree('wrong-rate')

        # The window made small and large through accessibility.
        for label, width, height in (('small', 560, 420), ('large', 1400, 900)):
            if window.act(f'size.{label}', 'resize', session.process.pid, 'Convolver', width, height):
                time.sleep(1.5)
                window.picture(f'size-{label}')

        self.list_in_window(window, track, settings)

    def list_in_window(self, window, track, settings):
        """A configuration list chosen through Choose File… (only the window
        keeps a whole list), then heard at each rate it names (F1 to F3)."""
        results, session, clip = self.results, self.session, self.package / CLIP
        work = self.folder / 'audible-list'
        work.mkdir()
        for example in (ECHO, REPEAT):
            shutil.copytree(self.package / example, work / example.name)
        listing = work / 'echo-48k-repeat-96k.txt'
        listing.write_text(f'{ECHO.name}/filter.cfg\n{REPEAT.name}/filter.cfg\n', encoding='utf-8')
        session.call('render', self.folder, 'list-before', 48000, 2, timeout=120)  # the project back at 48 kHz
        chosen = window.choose_file('list.choose', listing)
        time.sleep(2.0)
        text = session.settled(track)
        window.picture('list-chosen')
        tree = window.tree('list-chosen')
        loaded = results.check(
            'list.loaded',
            chosen and text.startswith('Filter loaded') and listing.name in tree,
            f'Status: {text}; the window names the list: {listing.name in tree}',
        )
        if not loaded:
            return
        self.restore(track, settings)
        wet48 = self.render('list-48000-wet', 48000)
        self.matches(
            'list.48000',
            wet48,
            self.expected('list-48000-expected', work / ECHO.name / 'filter.cfg', clip),
            "the list's echo at 48 kHz",
        )
        wet96, dry96 = self.wet_and_dry(track, 'list-96000', 96000)
        self.matches(
            'list.96000',
            wet96,
            self.expected('list-96000-expected', work / REPEAT.name / 'filter.cfg', dry96),
            "the list's repeat at 96 kHz, against REAPER's own resampling of the clip",
        )
        wet44, dry44 = self.wet_and_dry(track, 'list-44100', 44100)
        self.silent('list.44100', wet44, dry44, 'no entry for 44.1 kHz')
        results.add('list.44100-status', 'info', session.call('status', track)[0])
        window.picture('list-44100')
        self.matches(
            'list.48000-again',
            self.render('list-48000-again', 48000),
            wet48,
            'echo again at 48 kHz without choosing the list again',
        )

        # The project reopened with the list's files moved away (F3).
        project = self.folder / 'list.rpp'
        saved = session.call('save', project)[0]
        moved = work.with_name(work.name + '-moved-away')
        work.rename(moved)
        try:
            opened = session.call('open', project, timeout=60)
            text = session.settled(track)
            results.check(
                'list.reopened',
                saved == 'yes' and text.startswith('Filter loaded'),
                f'{opened[0]}: {opened[1]} track(s); Status: {text}',
            )
            self.matches(
                'list.reopened-96000',
                self.render('list-reopened-96000', 96000),
                wet96,
                'repeat at 96 kHz from the project, the files moved away',
            )
            self.matches(
                'list.reopened-48000',
                self.render('list-reopened-48000', 48000),
                wet48,
                'echo at 48 kHz from the project, the files moved away',
            )
        finally:
            moved.rename(work)

    # -- part 3: the Audio Unit's window through Apple's hosting, on a Mac --

    def in_downloads(self, window, source):
        """The filter chosen from a copy in Downloads, which a unit hosted out
        of process may not read. The copy is the filter and the files it
        names, in a folder this makes new, the filter under another name so
        that the window shows which file it holds. Only what was copied is
        removed again, however this ends."""
        results = self.results
        try:
            files = filter_files(source)
            size = sum(item.stat().st_size for item in files)
            if len(files) > COPY_FILES or size > COPY_BYTES:
                results.add(
                    'au.downloads',
                    'skip',
                    f'{source} needs {len(files)} files of {size} bytes: more than an example, so not copied',
                )
                return
            made = Path(tempfile.mkdtemp(prefix='convolver-trial-', dir=Path.home() / 'Downloads'))
        except OSError as error:
            results.add('au.downloads', 'skip', f'could not make a new folder in Downloads: {error}')
            return
        inner = made / source.parent.name
        copy = inner / f'in-downloads{source.suffix}'
        copied = []
        try:
            inner.mkdir()
            for item in files:
                target = copy if item == source else inner / item.name
                copied.append(target)
                shutil.copyfile(item, target)
            window.choose_file('downloads', copy)
            results.add(
                'au.status.downloads',
                'info',
                f'{copy.name}: Status: {window.value("Status")}; Filter: {window.value("Filter")}',
            )
            window.picture('downloads')
            window.tree('downloads')
        except OSError as error:
            results.add('au.downloads', 'skip', f'could not copy the example into {made}: {error}')
        finally:
            for target in copied:
                target.unlink(missing_ok=True)
            for folder in (inner, made):
                left = remove_if_empty(folder)
                if left:
                    # Something this did not put there: left where it is.
                    results.add('au.downloads-left', 'info', f'{folder} was not removed: {left}')

    def audio_unit(self):
        results = self.results
        example = INSTALLED_EXAMPLES / ECHO_44.name / 'filter.cfg'
        source = self.au_filter or (example if example.exists() else self.package / ECHO_44 / 'filter.cfg')
        output = self.folder / 'au-host.txt'
        with output.open('wb') as log:
            host = subprocess.Popen([self.au_tool, AU_CODES, '--seconds', '420'], stdout=log, stderr=subprocess.STDOUT)
            try:
                end = time.monotonic() + 100
                while (
                    time.monotonic() < end
                    and host.poll() is None
                    and 'READY' not in output.read_text(encoding='utf-8', errors='replace')
                ):
                    time.sleep(0.25)
                text = output.read_text(encoding='utf-8', errors='replace')
                if not results.check('au.window-opened', 'READY' in text, text):
                    return
                window = Window(
                    self.window_tool,
                    host.pid,
                    results,
                    self.folder,
                    'au',
                    own_dialogs=False,
                    all_pictures=self.all_pictures,
                )
                found = results.check('au.window-found', window.shown(), f'windows: {list(window.numbers().values())}')
                if not found:
                    return
                window.picture('opened')
                window.tree('opened')
                results.add('au.status.opened', 'info', window.value('Status'))

                window.choose_file('installed', source)
                results.add(
                    'au.status.installed',
                    'info',
                    f'{source}: {window.value("Status")}; Filter: {window.value("Filter")}',
                )
                window.picture('installed')
                window.tree('installed')

                self.in_downloads(window, source)

                window.gain_keys(lambda: window.value('Gain (dB)'))
                window.views()
                if window.act('size.large', 'resize', host.pid, 'Convolver', 1000, 800):
                    time.sleep(1.5)
                    window.picture('size-large')
            finally:
                if host.poll() is None:
                    host.terminate()
                    try:
                        host.wait(timeout=15)
                    except subprocess.TimeoutExpired:
                        host.kill()
                        host.wait()

    # -- the run ----------------------------------------------------------

    def part(self, name, action):
        """One part. A refusal or a fault ends that part; a host that
        stopped answering (StoppedError) is for the caller, which stops it."""
        try:
            return action()
        except StoppedError:
            raise
        except RefusedError as error:
            self.results.add(f'{name}.stopped', 'fail', f'REAPER refused: {error}')
        except NotInFrontError as error:
            self.results.add(
                f'{name}.stopped',
                'fail',
                f'another program was in front, so no key was pressed and the rest of this part was not run: {error}',
            )
        except Exception as error:  # noqa: BLE001 (a fault in one part must not lose the parts after it)
            self.results.add(f'{name}.stopped', 'fail', f'{type(error).__name__}: {error}')
        return None

    def profile_facts(self, profile, bundle):
        """What REAPER made of its own settings folder: the plug-ins it
        scanned (a count of any that are not Convolver or REAPER's own, not
        their names), and any list of another format, which it makes only
        when its effects browser is opened."""
        found, others = [], 0
        for cache in sorted(profile.parent.glob('reaper-vstplugins*.ini')):
            for line in cache.read_text(encoding='utf-8', errors='replace').splitlines():
                name = line.split('=')[0]
                if line.startswith('[') or not name:
                    continue
                if name.startswith('Convolver.'):
                    found.append(f'{cache.name}: {line}')
                elif not (name.startswith('rea') and '.vst.' in name):
                    others += 1
        more = sorted(
            path.name
            for pattern in ('reaper-*plugins*.ini', 'reaper-clap*.ini')
            for path in profile.parent.glob(pattern)
            if not path.name.startswith('reaper-vstplugins')
        )
        kept = [
            line
            for line in profile.read_text(encoding='utf-8', errors='replace').splitlines()
            if line.startswith(('vstpath', 'vstfullstate', 'verchk'))
        ]
        self.results.check(
            'reaper.profile',
            bool(found) and others == 0 and not more,
            f'REAPER was shown {bundle}; it lists {found or "no Convolver"}, {others} other VST plug-in(s) that are '
            f'not its own, and lists of other formats {more}; its settings now: {kept}',
        )

    def not_started(self, error):
        """REAPER did not get as far as the script: what it said while
        starting and, with --all-pictures, what it and the screen show."""
        session, results = self.session, self.results
        results.add(
            'reaper.started',
            'fail',
            f'REAPER did not start the script, and was stopped: {error}; {session.last_start_message()}',
        )
        if self.all_pictures and self.window_tool and session.process.poll() is None:
            window = Window(self.window_tool, session.process.pid, results, self.folder, 'reaper', all_pictures=True)
            numbers = window.numbers()
            results.add('reaper.windows', 'info', ' | '.join(' '.join(fields) for fields in numbers.values()))
            for index, (number, fields) in enumerate(numbers.items()):
                if fields[2] == 'on-screen':
                    window.picture(f'not-started-{index + 1}', number)
            window.tree('not-started', 'no window has this title, so all of them')
        self.whole_screen('reaper-not-started')

    def first_start(self):
        """Answers what REAPER asks on a first start with new settings, in
        the window that asks it and by its button, not by a key."""
        if not self.window_tool:
            return
        for words, button in FIRST_START:
            status, text = run([self.window_tool, 'answer', self.session.process.pid, words, button], timeout=30)
            if status == 0:
                self.results.add('reaper.first-start', 'info', f'REAPER asked: {text.strip()}')
            elif status != NOT_ASKED and text not in self.said:
                self.said.add(text)
                self.results.add('reaper.first-start', 'info', f'could not look for "{words}": {text.strip()}')

    def in_reaper(self):
        results = self.results
        profile, bundle = private_profile(self.folder, self.reaper_settings)
        if not bundle:
            results.add('reaper', 'fail', f'no installed Convolver.vst3 among {[str(path) for path in BUNDLES]}')
            return
        self.session = Session(self.reaper, self.folder, profile=profile, started=False)
        try:
            self.session.started(meanwhile=self.first_start)
        except (RefusedError, StoppedError) as error:
            try:
                self.part('reaper.not-started', lambda reason=str(error): self.not_started(reason))
            finally:
                self.session.close(ask=False)
            self.part('profile', lambda: self.profile_facts(profile, bundle))
            return
        except BaseException:
            self.session.close(ask=False)
            raise
        parts = [('facts', self.facts), ('rates', self.rates), ('six', self.six_outputs)]
        answering, running = True, ''
        try:
            for running, action in parts:
                self.part(running, action)
            running = 'undo'
            made = self.part('undo', self.undo_from_script)
            if not self.window_tool:
                results.add('window', 'skip', 'no --window-tool given')
            elif made:
                running = 'window'
                self.part('window', lambda: self.window(*made))
        except StoppedError as error:
            answering = False
            results.add(
                'reaper.stopped',
                'fail',
                f'REAPER was stopped in the part "{running}" without being asked to save, and no later part was '
                f'run in it: {error}',
            )
            self.whole_screen('reaper-stopped')
        except BaseException:
            # Interrupted (Control-C, the terminal closed): stop REAPER, ask it nothing.
            answering = False
            raise
        finally:
            quit_by_itself = self.session.close(ask=answering)
        if answering:
            results.check(
                'reaper.quit',
                quit_by_itself,
                'REAPER quit when asked' if quit_by_itself else 'REAPER had to be stopped',
            )
        self.part('profile', lambda: self.profile_facts(profile, bundle))

    def whole_screen(self, name):
        """With --all-pictures, the whole screen when a host does not answer:
        what is in the way is often a dialog of another program."""
        if self.all_pictures and Path(SCREENCAPTURE).exists():
            pictures = self.folder / 'pictures'
            pictures.mkdir(exist_ok=True)
            run([SCREENCAPTURE, '-x', pictures / f'screen-{name}.png'])

    def main(self):
        log = convolver_log()
        try:
            start = log.stat().st_size
        except OSError:
            start = 0
        kept = KeptSettings()
        sound = KeptSound(self.window_tool)
        if self.window_tool:
            self.results.add('sound.before', 'info', sound.said())
        try:
            if self.reaper:
                self.part('reaper', self.in_reaper)
            else:
                self.results.add('reaper', 'skip', 'left out with --skip-reaper')
            if self.au_tool and self.window_tool:
                try:
                    self.part('au', self.audio_unit)
                except StoppedError as error:
                    self.results.add('au.stopped', 'fail', f'the rest of this part was not run: {error}')
            else:
                self.results.add('au', 'skip', 'needs --au-tool and --window-tool')
        finally:
            # The hosts this started are stopped by now: Convolver's own files and the sound
            # devices' rates as they were, also when interrupted.
            changed, failed = kept.restore()
            if failed:
                self.results.add('settings.restored', 'fail', f"could not put back Convolver's own lists: {failed}")
            else:
                self.results.add(
                    'settings.restored',
                    'info',
                    f'put back as they were before the trial: {changed}' if changed else 'none had changed',
                )
            changed, failed = sound.restore()
            if failed:
                self.results.add(
                    'sound.restored',
                    'fail',
                    f'could not put a sound device back to its sample rate: {failed}; Audio MIDI Setup sets it',
                )
            elif self.window_tool:
                self.results.add(
                    'sound.restored',
                    'info',
                    f'put back to the sample rate it had before the trial: {changed}'
                    if changed
                    else 'no rate had changed',
                )
        try:
            data = log.read_bytes()
            new = data[start if len(data) >= start else 0 :]
            (self.folder / 'convolver-log.txt').write_bytes(new)
            lines = new.decode('utf-8', 'replace').splitlines()
            faults = sum(1 for line in lines if 'Audio fault' in line)
            self.results.check(
                'log.no-audio-fault',
                faults == 0,
                f'{faults} Audio fault line(s) among {len(lines)} new log lines',
            )
        except OSError as error:
            self.results.add('log', 'skip', f'no Convolver log at {log}: {error}')
        counts = ', '.join(f'{count} {result}' for result, count in sorted(self.results.counts.items()))
        print(f'trial: finished ({counts}). Results: {self.results.path}')
        return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n', maxsplit=1)[0])
    parser.add_argument('--package', help='the unzipped package folder, holding bin/ and examples/')
    parser.add_argument(
        '--folder', required=True, help='the folder for everything the trial writes; it must not exist yet'
    )
    parser.add_argument('--reaper', help='the REAPER program (default: /Applications/REAPER.app)')
    parser.add_argument(
        '--skip-reaper', action='store_true', help='leave out the REAPER parts (with --au-filter, no package is needed)'
    )
    parser.add_argument('--window-tool', help='the compiled scripts/smoke/window_tool.swift (a Mac)')
    parser.add_argument('--au-tool', help='the compiled scripts/smoke/au_host.swift (a Mac)')
    parser.add_argument(
        '--au-filter', help='the filter the Audio Unit part chooses (default: the installed 44.1 kHz echo)'
    )
    parser.add_argument(
        '--reaper-setting',
        action='append',
        default=[],
        metavar='KEY=VALUE',
        help="a line more for REAPER's own settings, such as a sound device on a machine that has none",
    )
    parser.add_argument(
        '--all-pictures',
        action='store_true',
        help='also take file dialogs, and the whole screen when REAPER does not answer; these can show other '
        'folders and windows, so this is for a test machine',
    )
    args = parser.parse_args(argv)
    if not args.skip_reaper or not args.au_filter:
        if not args.package:
            parser.error('--package is needed (all but --skip-reaper with --au-filter use it)')
        package = Path(args.package)
        needed = (CLI, CLIP, preset_of(ECHO), preset_of(REPEAT), preset_of(ECHO_44), CROSSOVER / 'filter.cfg')
        missing = [str(path) for path in needed if not (package / path).exists()]
        if missing:
            print(f'trial: {package} is not an unzipped package folder; missing: {", ".join(missing)}')
            return 2
    if not args.skip_reaper:
        if not reaper_check.find_reaper(args.reaper):
            print('trial: REAPER not found; give its program with --reaper')
            return 2
        if reaper_check.reaper_running():
            print('trial: REAPER is running. Save your work, quit REAPER, and run this again.')
            return 2
    folder = Path(args.folder)
    try:
        # Made here and new, so that nothing in it is anyone else's.
        folder.mkdir(parents=True)
    except FileExistsError:
        print(f'trial: {folder} exists already; name a folder that does not, and the trial makes it')
        return 2
    except OSError as error:
        print(f'trial: could not make {folder}: {error}')
        return 2

    signals = [getattr(signal, name) for name in ('SIGINT', 'SIGTERM', 'SIGHUP') if hasattr(signal, name)]

    def interrupted(number, _frame):
        # The parts' own clean-up runs (the hosts stopped, the copy in Downloads removed, the
        # lists put back), and a second signal, as a closing terminal sends, does not cut it short.
        for later in signals:
            signal.signal(later, signal.SIG_IGN)
        raise KeyboardInterrupt('Control-C' if number == signal.SIGINT else f'signal {number}')

    for number in signals:
        signal.signal(number, interrupted)
    try:
        return Trial(args).main()
    except KeyboardInterrupt as error:
        print(f'trial: interrupted ({error}); what it had found is in {folder}')
        return 130


if __name__ == '__main__':
    sys.exit(main())
