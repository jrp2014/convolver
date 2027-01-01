#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A trial of the unattended release smoke test (HOST-31), for one run on a Mac.

It asks the person nothing, and it needs no macOS permission to control
other programs: it sends no key to one and presses nothing in one's window.
It records whether a script can do what the smoke test's questions ask a
person to do:

1. In REAPER, through scripts/reaper/serve.lua (one REAPER, a command at a
   time): a filter rendered at its own rate and compared with the
   command-line tool's render, silence at another rate, the same sound once
   the rate is back, a 96 kHz filter against REAPER's own resampling of the
   clip, the project reopened, the crossover on six outputs, and what
   REAPER's Undo holds after a parameter set from a script.
2. With --window-tool (a Mac): Convolver's window in REAPER, opened by the
   script and captured by its window number, where the program this runs
   under may take pictures of other programs' windows (Screen & System
   Audio Recording); where it may not, the pictures are left out.
3. With --host-tool (a Mac): the installed Audio Unit in
   scripts/smoke/trial_host.m, a host of the trial's own that works the
   unit's window from inside its own process: the Show bar, a filter
   dropped on the window, the Gain box with key presses, Gain mode, a
   filter for another sample rate, a configuration list at three rates and
   the window resized; then the same unit's window out of process, as
   GarageBand hosts it, which can be shown but not worked. That host's
   window floats above the others, since Convolver does not refresh a
   window nobody can see; if it goes out of sight all the same, the rest of
   the part is recorded as skipped.

Everything goes into FOLDER, which the trial makes and which must not exist
yet: trial-results.tsv (one line a finding), the renders, pictures/, trees/
and the Convolver log's new lines. Exit status 0 when the run finished,
whatever it found; 2 when it could not start.

What it leaves alone. REAPER runs with settings of its own, in
FOLDER/reaper-profile, where the installed Convolver.vst3 is the one VST
plug-in it is shown: REAPER's ordinary settings, its recent projects and its
other plug-ins are neither read nor changed. On a Mac those settings name
the default sound output and no input, so that REAPER does not ask which
sound device to use. When REAPER or the trial's own host stops answering,
the trial sends it nothing more, stops it (REAPER without asking it to
save), and runs no further part in it. The trial writes nothing outside
FOLDER, where REAPER's folder for recordings is too. The programs it runs
write what they always write: Convolver its log and its own lists, and
macOS its preference file for REAPER. Convolver's Recent Filters list and
Response view choices, which a filter or a view chosen in the window
changes for every host, are put back as they were once the hosts have
stopped, and so are the sample rates of the Mac's default sound output and
input, which REAPER sets to the rate of what it renders: both before
anything is reported, also when the run is interrupted. No picture of REAPER's windows is taken while it has
another window open besides Convolver's, since a dialog can show other
folders.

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
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import reaper_check

CLIP = Path('examples/host-audio/transients-48000-stereo.wav')
ECHO = Path('examples/echo-48000-stereo')
ECHO_44 = Path('examples/echo-44100-stereo')
REPEAT = Path('examples/repeat-96000-stereo')
CROSSOVER = Path('examples/first-use/crossover')
# A program's file ends ".exe" on Windows.
WINDOWS = os.name == 'nt'
EXE = '.exe' if WINDOWS else ''
CLI = Path(f'bin/convolver{EXE}')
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
    # Windows: the account's own folder, then the one Convolver's installer
    # uses. The names are those a 64-bit and a 32-bit program both see.
    *(
        Path(os.environ[name]) / folder / 'Convolver.vst3'
        for name, folder in (('LOCALAPPDATA', 'Programs/Common/VST3'), ('COMMONPROGRAMW6432', 'VST3'))
        if os.environ.get(name)
    ),
)
# REAPER's vstfullstate: what a new installation holds (837, seen with
# 7.86) and the values REAPER adds once it has put its usual plug-in
# folders in the path: 8192 (seen on Linux), 32768 (on macOS) and, on
# Windows, 16384 as well (58181 after its first start there).
VST_SETTINGS = 837 | 8192 | 32768 | (16384 if WINDOWS else 0)
# The files Convolver's window keeps for every host: the Recent Filters list
# and the Response view's choices and size.
WINDOW_SETTINGS = ('recent-filters.txt', 'response-view.txt')
# The window level of a program's alerts and modal panels on a Mac (its
# main window is at 0, floating windows at 1 to 3).
ALERT_LEVEL = 8
# The size in points from which another window of the host counts as a
# dialog.
DIALOG_SIZE = (300, 200)
# Seconds a picture of another program's window may take. Where macOS asks
# whether the program this runs under may go on recording the screen, the
# picture waits for the answer; the trial does not.
PICTURE_WAIT = 20

# REAPER on a Mac asks which sound device to use, and runs no script until
# it is answered, unless its settings hold a block size and a name for the
# input and the output device (read from REAPER 7.86's own program). A name
# that begins "<default" is the system's default device, and "<none>" none.
# It asks the device for the rate the trial's projects start at, so that
# the first filter meets its own rate whatever rate the device was left at.
MAC_SOUND = (
    'coreaudiobs=512',
    'coreaudioindevnew=<none>',
    'coreaudiooutdevnew=<default system output>',
    'coreaudiosrate=48000',
    'coreaudiosrateuse=1',
)


def convolver_log():
    given = os.environ.get('CONVOLVER_LOG')
    return Path(given) if given else reaper_check.LOG


@contextlib.contextmanager
def undisturbed():
    """Control-C, a closing terminal and a request to end are ignored
    meanwhile, by this program and by the ones it starts."""
    names = [getattr(signal, name) for name in ('SIGINT', 'SIGTERM', 'SIGHUP') if hasattr(signal, name)]
    before = {}
    with contextlib.suppress(ValueError):  # Not the main thread: nothing to set.
        for number in names:
            before[number] = signal.signal(number, signal.SIG_IGN)
    try:
        yield
    finally:
        for number, handler in before.items():
            signal.signal(number, handler)


def say(text):
    """A line for the person. Control-C or a closed Terminal window ends
    whatever reads this program's output before the run has put things back,
    so a line that cannot be written is dropped."""
    with contextlib.suppress(OSError, ValueError):
        print(text, flush=True)


class Results:
    """trial-results.tsv: one line a finding, written as it happens."""

    def __init__(self, path):
        self.path = path
        self.counts = {}

    def add(self, key, result, detail=''):
        detail = ' '.join(str(detail).split())
        self.counts[result] = self.counts.get(result, 0) + 1
        with self.path.open('a', encoding='utf-8') as file:
            file.write(f'{key}\t{result}\t{detail}\n')
        say(f'{result.upper():5} {key}: {detail}'[:400])
        return result != 'fail'

    def check(self, key, passed, detail=''):
        return self.add(key, 'pass' if passed else 'fail', detail)


class RefusedError(Exception):
    """A host answered a command with an error."""


class StoppedError(Exception):
    """A host gave no answer in time, or exited: nothing more is asked of it."""


class OutOfSightError(RefusedError):
    """The trial's own host would not read its window, which is not in sight
    (covered, on another desktop, the screen locked): Convolver does not
    refresh such a window, so what it shows would be old."""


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

    def differing(self):
        """The names of the files that are no longer as they were."""
        return [str(path) for path, before in self.before.items() if self.read(path) not in (False, before)]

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
        self.offered = {}
        self.before = self.read()

    def read(self):
        """[(output or input, device number, rate in Hz, name)]: a row for
        the default output and one for the default input, which can be one
        device, so the rows are kept apart by what the device is used for."""
        rows = []
        if self.tool:
            status, text = run([self.tool, 'sound'], timeout=30)
            for line in text.splitlines() if status == 0 else ():
                fields = line.split('\t')
                if len(fields) >= 4:
                    rows.append(tuple(fields[:4]))
                    offered = fields[4].split(',') if len(fields) > 4 else []
                    self.offered[tuple(fields[:2])] = [entry for entry in offered if entry]
        return rows

    def said(self):
        return '; '.join(f'{role} "{name}" at {rate} Hz' for role, _, rate, name in self.before) or 'not read'

    @staticmethod
    def offers(offered, rate):
        """Whether `rate` is among what a device offers: each entry is one
        rate or, as Core Audio also gives them, a range written low-high.
        None when no entry could be read as either."""
        read = False
        for entry in offered:
            low, _, high = entry.partition('-')
            if low.isdigit() and (high.isdigit() or not high):
                read = True
                if int(low) <= rate <= int(high or low):
                    return True
        return False if read else None

    def without(self, rate):
        """The output devices that say which rates they offer and do not offer `rate`."""
        return [
            f'"{name}" offers {", ".join(self.offered[(role, device)])} Hz'
            for role, device, _, name in self.before
            if role == 'output' and self.offers(self.offered.get((role, device), ()), rate) is False
        ]

    def restore(self):
        """Puts back each rate that changed: (what was put back, what could not be)."""
        now = {device: rate for _, device, rate, _ in self.read()}
        changed, failed, done = [], [], set()
        for _, device, rate, name in self.before:
            # One device can be both the output and the input: set it once.
            if device in done or now.get(device) == rate:
                continue
            done.add(device)
            status, text = run([self.tool, 'sound-rate', device, rate], timeout=30)
            (changed if status == 0 else failed).append(f'"{name}" to {rate} Hz ({text.strip()})')
        return changed, failed


def link_folder(link, target):
    """Makes `link` a folder that is `target`: a symbolic link, or a
    junction where Windows does not let this account make one. Raises
    OSError when the folder is not there afterwards."""
    said = ''
    try:
        link.symlink_to(target, target_is_directory=True)
    except OSError as error:
        said = str(error)
    if not link.is_dir() and WINDOWS:
        said = f'{said}; mklink /J: {run(["cmd", "/c", "mklink", "/J", link, target])[1]}'
    if not link.is_dir():
        raise OSError(f'no link to {target} could be made at {link}: {said or "nothing is there"}')


def private_profile(folder, settings=()):
    """Settings of REAPER's own for this run, in a new folder: (its
    reaper.ini, the bundle REAPER is shown or None). The one folder REAPER
    scans for VST plug-ins holds a link to the installed Convolver.vst3, so
    that it loads the installed plug-in and looks at no other, and its
    default folder for recordings is in there too. Where Windows lets no
    link be made, REAPER is shown the folder the bundle is installed in,
    with whatever else that holds. On a Mac the settings
    name the sound devices (MAC_SOUND). `settings` are further
    KEY=VALUE lines (a sound device for a machine without one)."""
    profile = folder / 'reaper-profile'
    plug_ins = profile / 'vst3'
    plug_ins.mkdir(parents=True)
    bundle = next((path for path in BUNDLES if path.exists()), None)
    scanned = plug_ins
    if bundle:
        try:
            link_folder(plug_ins / bundle.name, bundle)
        except OSError:
            if not WINDOWS:
                raise
            scanned = bundle.parent
    # REAPER names the setting by processor; the others are ignored.
    lines = [f'{key}={scanned}' for key in ('vstpath', 'vstpath64', 'vstpath_arm64')]
    # REAPER adds its usual plug-in folders to a path it has not yet added
    # them to, and would then scan every plug-in in them: this says it has.
    lines.append(f'vstfullstate={VST_SETTINGS}')
    # No look on the network for a newer REAPER, which can end in a dialog.
    lines.append('verchk=0')
    # Without this REAPER makes "REAPER Media" in Documents, which on a Mac
    # can bring a question about access to that folder.
    media = profile / 'media'
    media.mkdir()
    lines.append(f'default_media_path={media}')
    if sys.platform == 'darwin':
        lines.extend(MAC_SOUND)
    ini = profile / 'reaper.ini'
    ini.write_text('\n'.join(['[REAPER]', *lines, *settings]) + '\n', encoding='utf-8')
    return ini, bundle


class Session:
    """One REAPER process running serve.lua, which does a command at a time."""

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

    def started(self, timeout=90):
        """Waits for the script's first answer. The caller stops REAPER
        (close) when this raises."""
        self.wait(0, timeout)

    def last_start_message(self):
        try:
            lines = self.splash.read_text(encoding='utf-8', errors='replace').strip().splitlines()
        except OSError:
            return 'REAPER wrote no start-up messages'
        return (
            f'the last of its {len(lines)} start-up message(s): {lines[-1][:200]!r}' if lines else 'no start-up message'
        )

    def answered(self, number):
        """The values of the answer numbered `number`, or None while it is not there."""
        try:
            fields = self.answer.read_text(encoding='utf-8').rstrip('\n').split('\t')
        except OSError:
            # Not there yet, or, on Windows, being replaced at this moment.
            return None
        if not fields or fields[0] != str(number):
            return None
        values = [reaper_check.unescape(field) for field in fields[2:]]
        if fields[1] != 'ok':
            raise RefusedError('; '.join(values))
        return values

    def wait(self, number, timeout):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            values = self.answered(number)
            if values is None and self.process.poll() is not None:
                # REAPER answers "quit" and is gone: it may have done both
                # between that look and this one, so look once more.
                values = self.answered(number)
                if values is None:
                    raise StoppedError(f'REAPER exited (status {self.process.returncode}) before answering')
            if values is not None:
                return values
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


def preset_of(example):
    return example / f'{example.name}.vstpreset'


class Window:
    """A host's windows as macOS lists them, and pictures of the one that
    shows Convolver. Nothing in them is read or worked: that would need the
    permission to control other programs."""

    # Why no more pictures are tried in this run, once one was not taken.
    gave_up = ''

    def __init__(self, tool, pid, results, folder, prefix, *, all_pictures=False):
        self.program, self.pid, self.results, self.folder, self.prefix = tool, pid, results, folder, prefix
        # Pictures also while the host has another window open, which can
        # show other folders: only a test machine takes them.
        self.all_pictures = all_pictures
        # The host's windows from before it showed Convolver's.
        self.known = {}
        _, self.permissions = run([tool, 'permissions'], timeout=30)
        # Whether the program this runs under may take pictures of other programs' windows.
        self.pictures = 'screen=yes' in self.permissions

    def numbers(self):
        """The host's windows as window_tool lists them: {number: fields}."""
        status, text = run([self.program, 'windows', self.pid], timeout=60)
        found = {}
        if status == 0:
            for line in text.splitlines():
                fields = line.split('\t')
                if len(fields) >= 4 and fields[0].isdigit():
                    found[fields[0]] = fields
        return found

    def shown(self):
        """The number of the largest window on screen that the host has
        gained since `known`, below the level of its alerts: Convolver's.
        REAPER on a Mac floats a plug-in's window one level above its main
        window."""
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

    def picture(self, name, number=None):
        """A picture of the host's window `number`, by default Convolver's:
        not without the permission for pictures, and not while the host has
        another window open over it (unless --all-pictures)."""
        key = f'{self.prefix}.picture.{name}'
        if not self.pictures:
            return self.results.add(
                key,
                'skip',
                'not taken: the program this runs under may not take pictures of other programs '
                f'(Screen & System Audio Recording; {self.permissions})',
            )
        if Window.gave_up:
            return self.results.add(key, 'skip', f'not tried: {Window.gave_up}')
        others = [] if number or self.all_pictures else self.others()
        if others:
            return self.results.add(
                key, 'fail', f'not taken: the host has another window open, which may show other folders: {others}'
            )
        number = number or self.shown()
        if number is None:
            return self.results.add(key, 'fail', 'the host shows no window to take')
        pictures = self.folder / 'pictures'
        pictures.mkdir(exist_ok=True)
        path = pictures / f'{self.prefix}-{name}.png'
        status, text = run([SCREENCAPTURE, '-x', '-o', '-l', number, path], timeout=PICTURE_WAIT)
        size = path.stat().st_size if path.exists() else 0
        if status != 0 or not size:
            # macOS may be asking whether this program may go on taking pictures: no more are tried.
            Window.gave_up = f'the picture {path.name} was tried and not taken, so no more were tried'
        detail = f'{path.name}: {size} bytes'
        if size:
            _, sips = run([SIPS, '-g', 'pixelWidth', '-g', 'pixelHeight', path])
            detail += ', ' + ' '.join(sips.split()[-4:])
        return self.results.check(key, status == 0 and size > 0, detail + (f'; {text}' if text else ''))


class OwnHost:
    """trial_host with the installed Audio Unit: a command at a time on its
    standard input, its answers read from what it writes. It works the
    unit's window from inside its own process, which needs no permission."""

    # Seconds an answer is waited for, seconds Status must hold still, and
    # seconds a window that is out of sight is given to come back.
    patience = 30
    still = 1.0
    out_of_sight = 10

    def __init__(self, tool, results, folder, prefix, *, out_of_process=False, seconds=420, environment=None):
        self.results, self.folder, self.prefix = results, folder, prefix
        self.output = folder / f'{prefix}-output.txt'
        self.number = 0
        self.log = self.output.open('wb')
        # What the system's frameworks write goes to a file of its own, so
        # that it cannot come between an answer's lines.
        self.errors = (folder / f'{prefix}-errors.txt').open('wb')
        self.process = subprocess.Popen(
            [tool, AU_CODES, '--seconds', str(seconds), *(['--out-of-process'] if out_of_process else [])],
            stdin=subprocess.PIPE,
            stdout=self.log,
            stderr=self.errors,
            env={**os.environ, **environment} if environment else None,
        )

    def said_last(self, lines=6):
        """The end of what the system and the host wrote as errors, for a finding's detail."""
        try:
            text = (self.folder / f'{self.prefix}-errors.txt').read_bytes().decode('utf-8', 'replace')
        except OSError:
            return ''
        return ' / '.join(line.strip() for line in text.splitlines()[-lines:] if line.strip())

    def text(self, start=0):
        return self.output.read_bytes()[start:].decode('utf-8', 'replace')

    def ready(self, timeout=100):
        """What the host wrote until its window was up, or until it gave up."""
        end = time.monotonic() + timeout
        while time.monotonic() < end and self.process.poll() is None and 'READY' not in self.text():
            time.sleep(0.25)
        return self.text()

    def call(self, command, *arguments):
        """The lines the host answers a command with. RefusedError when it
        could not do it (OutOfSightError when its window stayed out of sight);
        StoppedError when it gave no answer, after which it is sent nothing
        more."""
        end = time.monotonic() + self.out_of_sight
        while True:
            lines, refusal = self.once(command, *arguments)
            if refusal is None:
                return lines
            if not refusal.startswith(f'{command}: not in sight'):
                raise RefusedError(refusal)
            if time.monotonic() >= end:
                raise OutOfSightError(refusal)
            time.sleep(0.5)

    def once(self, command, *arguments):
        """(the answer's lines, None), or (None, why the host refused)."""
        self.number += 1
        fields = [str(self.number), command, *(str(argument) for argument in arguments)]
        if any('\t' in field or '\n' in field for field in fields):
            return None, f'{command}: a tab or a line break cannot be sent: {fields[2:]}'
        start = self.output.stat().st_size
        try:
            self.process.stdin.write(('\t'.join(fields) + '\n').encode('utf-8'))
            self.process.stdin.flush()
        except (OSError, ValueError) as error:
            raise StoppedError(f'the host took no command "{command}": {error}') from error
        mark = f'== {self.number} '
        end = time.monotonic() + self.patience
        while time.monotonic() < end:
            lines = self.text(start).split('\n')[:-1]  # Whole lines only.
            for index, line in enumerate(lines):
                if line.startswith(mark):
                    outcome = line[len(mark) :]
                    if outcome != 'ok':
                        reason = outcome[len('failed: ') :] if outcome.startswith('failed: ') else outcome
                        return None, f'{command}: {reason}'
                    return lines[:index], None
            if self.process.poll() is not None:
                raise StoppedError(f'the host exited (status {self.process.returncode}) at the command "{command}"')
            time.sleep(0.05)
        raise StoppedError(f'the host gave no answer to "{command}" within {self.patience} s')

    def act(self, key, command, *arguments, wants=None):
        """Has the host do a command: a finding that passes when the host
        did it and, with `wants`, when its answer also holds that text."""
        try:
            lines = self.call(command, *arguments)
        except OutOfSightError:
            raise
        except RefusedError as error:
            return self.results.add(f'{self.prefix}.{key}', 'fail', str(error))
        said = ' '.join(lines) or 'done'
        if wants is not None and wants not in said:
            return self.results.add(f'{self.prefix}.{key}', 'fail', f'{said} (expected: {wants})')
        return self.results.add(f'{self.prefix}.{key}', 'pass', said)

    def value(self, label):
        try:
            return ' '.join(self.call('value', label)).strip()
        except OutOfSightError:
            raise
        except RefusedError as error:
            return f'(not read: {error})'

    def parameters(self):
        """The unit's parameters as its host reads them: {name: value}."""
        try:
            return dict(line.split('=', 1) for line in self.call('parameters') if '=' in line)
        except RefusedError as error:
            return {'(not read)': str(error)}

    def settled(self, timeout=15):
        """Status once it has held still for a second and no longer says it is loading."""
        end = time.monotonic() + timeout
        last, since = None, time.monotonic()
        while time.monotonic() < end:
            now = self.value('Status')
            if now != last:
                last, since = now, time.monotonic()
            elif time.monotonic() - since >= self.still and 'oading' not in now:
                break
            time.sleep(0.25)
        return last or ''

    def picture(self, name):
        """The window's content as the host itself draws it into a file."""
        pictures = self.folder / 'pictures'
        pictures.mkdir(exist_ok=True)
        return self.act(f'picture.{name}', 'picture', pictures / f'{self.prefix}-{name}.png')

    def tree(self, name):
        """What accessibility says of the window, as the host itself reads it."""
        try:
            lines = self.call('tree')
        except OutOfSightError:
            raise
        except RefusedError as error:
            self.results.add(f'{self.prefix}.tree.{name}', 'fail', str(error))
            return ''
        trees = self.folder / 'trees'
        trees.mkdir(exist_ok=True)
        text = '\n'.join(lines)
        (trees / f'{self.prefix}-{name}.txt').write_text(text + '\n', encoding='utf-8')
        self.results.check(
            f'{self.prefix}.tree.{name}', len(lines) > 5, f'{len(lines)} lines in trees/{self.prefix}-{name}.txt'
        )
        return text

    def views(self):
        """Each view of the Show bar."""
        for view in ('Speakers', 'Reverb', 'Details', 'Response'):
            names = (view, 'Outputs') if view == 'Speakers' else (view,)
            if self.act(f'show.{view}', 'choose', 'Show', *names):
                time.sleep(0.5)
                self.picture(f'show-{view.lower()}')
                self.tree(f'show-{view.lower()}')

    def gain_keys(self):
        """The Gain box: Return sets what was typed, and Escape puts the old
        value back. The keys go as the application takes them from its queue
        and sends them to the window; where that changes nothing (macOS may
        act on such a key only in the program in front, which this never
        is), they go straight to the box, as a plug-in's host hands them on,
        and only that second way counts. Returns the Gain that then stands,
        as it was typed, or None where the keys did not set it."""
        results, prefix = self.results, self.prefix
        results.add(f'{prefix}.keys.sight', 'info', ' '.join(self.call('sight')))
        found = self.keys_once('window', '-12', '-3')
        if all(passed for _, passed, _ in found):
            for key, _, detail in found:
                results.add(f'{prefix}.keys.{key}', 'pass', detail)
            return '-12'
        for key, passed, detail in found:
            results.add(
                f'{prefix}.keys.by-window.{key}', 'info', f'{"as expected" if passed else "NOT as expected"}: {detail}'
            )
        found = self.keys_once('responder', '-9', '-4')
        for key, passed, detail in found:
            results.check(f'{prefix}.keys.{key}', passed, f'keys straight to the box: {detail}')
        return '-9' if all(passed for _, passed, _ in found) else None

    def keys_once(self, route, first, second):
        """[(what, whether it was as expected, detail)] of FIRST and Return,
        then SECOND and Escape, typed in the Gain box by `route`."""

        def unit():
            return self.parameters().get('Gain', '(not read)')

        def reads(value):
            """Whether the unit's own Gain is the number typed: the box alone
            could show it without the parameter having taken it."""
            try:
                return float(unit()) == float(value)
            except ValueError:
                return False

        def did(command, *arguments):
            try:
                return True, ' '.join(self.call(command, *arguments)) or 'done'
            except OutOfSightError:
                raise
            except RefusedError as error:
                return False, str(error)

        found = [('before', True, f'box {self.value("Gain (dB)")!r}, the unit {unit()!r}')]
        for key, command, argument in (('route', 'keys', route), ('focus', 'focus', 'Gain (dB)')):
            done, detail = did(command, argument)
            found.append((key, done, detail))
            if not done:
                return found
        found.append(('type-first', *did('type', first)))
        found.append(('return', *did('key', 'return')))
        time.sleep(0.3)
        box = self.value('Gain (dB)')
        found.append(
            (
                'return-sets',
                box.startswith(first) and reads(first),
                f'after {first} and Return the box holds {box!r} and the unit reads {unit()!r}',
            )
        )
        found.append(('focus-again', *did('focus', 'Gain (dB)')))
        found.append(('type-second', *did('type', second)))
        time.sleep(0.3)
        pending = self.value('Gain (dB)')
        found.append(('escape', *did('key', 'escape')))
        time.sleep(0.3)
        after = self.value('Gain (dB)')
        found.append(
            (
                'escape-restores',
                pending.startswith(second) and after == box and not after.startswith(second) and reads(first),
                f'the box held {pending!r}; after Escape it holds {after!r}, the unit reads {unit()!r}',
            )
        )
        return found

    def loaded(self, key, what, name):
        """Whether the window says the filter it was given is loaded: the
        badge reads Loaded, or Active while the host plays."""
        status, shown = self.settled(), self.value('Filter')
        return self.results.check(
            f'{self.prefix}.{key}',
            status.startswith(('Loaded', 'Active')) and name in shown,
            f'{what}: Status: {status}; Filter: {shown}',
        )

    def list_at_rates(self, package):
        """A configuration list dropped on the window (only the window keeps
        a whole list), then the host at each rate the list names and at one
        it does not."""
        results, prefix = self.results, self.prefix
        work = self.folder / 'audible-list'
        work.mkdir()
        for example in (ECHO, REPEAT):
            shutil.copytree(package / example, work / example.name)
        listing = work / 'echo-48k-repeat-96k.txt'
        listing.write_text(f'{ECHO.name}/filter.cfg\n{REPEAT.name}/filter.cfg\n', encoding='utf-8')
        if not self.act('list.drop', 'drop', listing):
            return
        if not self.loaded('list.48000', 'the list with the host at 48 kHz', listing.name):
            self.tree('list-not-loaded')
            return
        self.picture('list-48000')
        tree = self.tree('list-48000')
        results.check(
            f'{prefix}.list.named', listing.name in tree, f'accessibility names the list: {listing.name in tree}'
        )
        if self.act('list.rate.96000', 'rate', 96000):
            self.loaded('list.96000', 'the list with the host at 96 kHz', listing.name)
            self.picture('list-96000')
        if self.act('list.rate.44100', 'rate', 44100):
            results.add(
                f'{prefix}.list.44100',
                'info',
                f'no entry for 44.1 kHz: Status: {self.settled()}; Filter: {self.value("Filter")}',
            )
            self.picture('list-44100')
        if self.act('list.rate.48000-again', 'rate', 48000):
            self.loaded('list.48000-again', 'at 48 kHz again without the list dropped again', listing.name)

    def close(self, *, ask=True):
        """Ends the host: asked to quit (`ask`), and stopped if it does not."""
        try:
            if ask and self.process.poll() is None:
                self.process.stdin.write(b'0\tquit\n')
                self.process.stdin.flush()
                self.process.wait(timeout=10)
        except (OSError, ValueError, subprocess.TimeoutExpired):
            pass
        finally:
            if self.process.poll() is None:
                self.process.terminate()
                try:
                    self.process.wait(timeout=15)
                except subprocess.TimeoutExpired:
                    self.process.kill()
                    self.process.wait()
            with contextlib.suppress(OSError, ValueError):
                self.process.stdin.close()
            self.log.close()
            self.errors.close()


class Trial:
    def __init__(self, args):
        self.package = Path(args.package).resolve() if args.package else None
        self.folder = Path(args.folder).resolve()
        self.reaper = None if args.skip_reaper else reaper_check.find_reaper(args.reaper)
        self.window_tool = args.window_tool
        self.host_tool = args.host_tool
        self.host_filter = Path(args.host_filter).resolve() if args.host_filter else None
        self.all_pictures = args.all_pictures
        self.reaper_settings = tuple(args.reaper_setting)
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
        started = session.call('new', 48000)
        if len(started) > 1 and 'opened again: yes' in started[1]:
            self.results.add('reaper.project-rate', 'info', started[1])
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
        """The window opened by REAPER's own script and pictured from
        outside. Nothing in it is pressed: working another program's window
        needs the permission to control it, which the trial does not use."""
        results, session = self.results, self.session
        window = Window(
            self.window_tool, session.process.pid, results, self.folder, 'window', all_pictures=self.all_pictures
        )
        results.add('window.permissions', 'info', window.permissions)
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
        results.add('window.shown', 'info', f'REAPER says of the window: {session.call("shown", track)}')
        window.picture('opened')

        # A filter for another rate, by preset: what the window then shows.
        applied = session.call('preset', track, self.package / preset_of(ECHO_44))[0]
        time.sleep(2.0)
        results.add(
            'window.wrong-rate', 'info', f'preset applied {applied}; Status: {session.call("status", track)[0]}'
        )
        window.picture('wrong-rate')

        # The first filter again, and the window closed by REAPER's script.
        session.call('preset', track, self.package / preset_of(ECHO))
        text = session.settled(track)
        self.restore(track, settings)
        session.call('show', track, 0)
        time.sleep(1.5)
        left = [number for number in new if window.numbers().get(number, ['', '', 'hidden'])[2] == 'on-screen']
        results.check(
            'window.closed',
            text.startswith('Filter loaded') and not left,
            f'Status with the first filter again: {text}; of the window, still on screen: {left}',
        )

    # -- part 3: the Audio Unit's window in the trial's own host, on a Mac --

    def own_host(self):
        """The installed unit in this trial's host, in the host's own
        process, its window worked from inside it."""
        results = self.results
        example = INSTALLED_EXAMPLES / ECHO_44.name / 'filter.cfg'
        source = self.host_filter or (example if example.exists() else self.package / ECHO_44 / 'filter.cfg')
        host = OwnHost(self.host_tool, results, self.folder, 'host')
        finished = False
        try:
            text = host.ready()
            if not results.check('host.window-opened', 'READY' in text, text):
                return
            host.picture('opened')
            host.tree('opened')
            results.add('host.status.opened', 'info', host.value('Status'))
            host.views()

            # A filter dropped on the window, as from Finder, at the rate the host starts at.
            if host.act('drop.filter', 'drop', source):
                host.loaded('drop.loaded', f'{source} dropped on the window', source.name)
                host.picture('filter')
                host.tree('filter')

            host.gain_keys()
            for mode in ('Auto (Estimated)', 'Manual'):
                if host.act(f'mode.choose.{mode}', 'choose', 'Gain mode', mode):
                    time.sleep(0.5)
                    results.add(
                        f'host.mode.after.{mode}',
                        'info',
                        f'the menu holds {host.value("Gain mode")!r}; the unit: {host.parameters()}',
                    )
            host.picture('after-gain-mode')

            # The same filter with the host at another rate: what the window then shows.
            if host.act('rate.48000', 'rate', 48000):
                status = host.settled()
                said = f'the 44.1 kHz filter with the host at 48 kHz: Status: {status}'
                if status.startswith('Mismatch'):
                    results.add('host.wrong-rate', 'pass', said)
                elif status.startswith('Waiting for host'):
                    # This host plays nothing, and on a Mac the window then
                    # waited (28 December 2026): no rate was compared, so
                    # nothing is shown either way.
                    results.add('host.wrong-rate', 'skip', f'{said}; the host plays nothing, so no rate was compared')
                else:
                    results.add('host.wrong-rate', 'fail', f'{said} (expected: Mismatch)')
                host.picture('wrong-rate')
                host.tree('wrong-rate')

            if self.package:
                host.list_at_rates(self.package)

            for label, width, height in (('small', 560, 420), ('large', 1400, 900)):
                if host.act(f'size.{label}', 'resize', width, height):
                    time.sleep(0.5)
                    host.picture(f'size-{label}')
            results.add('host.parameters', 'info', str(host.parameters()))
            finished = True
        except OutOfSightError as error:
            # The host answers; its window cannot be read. The rest would read old text.
            finished = True
            results.add(
                'host.out-of-sight',
                'skip',
                f'the rest of this part was not run; leave the window in sight and run the trial again: {error}',
            )
        finally:
            # One that stopped answering, or a run that was interrupted: stopped, and sent nothing more.
            host.close(ask=finished)

    def remote_host(self):
        """The same unit out of process, as GarageBand hosts it: its window
        comes up and has a size. It can be pictured from outside, where
        pictures are allowed, but not read or worked."""
        results = self.results
        host = OwnHost(self.host_tool, results, self.folder, 'remote', out_of_process=True, seconds=120)
        finished = False
        try:
            text = host.ready()
            if not results.check('remote.window-opened', 'READY' in text, text):
                return
            if self.window_tool:
                window = Window(
                    self.window_tool, host.process.pid, results, self.folder, 'remote', all_pictures=self.all_pictures
                )
                time.sleep(1.5)
                window.picture('opened')
            finished = True
        finally:
            host.close(ask=finished)

    # -- the run ----------------------------------------------------------

    def part(self, name, action):
        """One part. A refusal or a fault ends that part; a host that
        stopped answering (StoppedError) is for the caller, which stops it."""
        try:
            return action()
        except StoppedError:
            raise
        except RefusedError as error:
            self.results.add(f'{name}.stopped', 'fail', f'the host refused: {error}')
        except Exception as error:  # noqa: BLE001 (a fault in one part must not lose the parts after it)
            self.results.add(f'{name}.stopped', 'fail', f'{type(error).__name__}: {error}')
        return None

    def host_part(self, name, action):
        """A part in the trial's own host, which is stopped when it gives no answer."""
        try:
            self.part(name, action)
        except StoppedError as error:
            self.results.add(
                f'{name}.stopped', 'fail', f'the host was stopped and the rest of this part was not run: {error}'
            )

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
            if line.startswith(('vstpath', 'vstfullstate', 'verchk', 'coreaudio', 'default_media_path'))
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
        self.whole_screen('reaper-not-started')

    def in_reaper(self):
        results = self.results
        profile, bundle = private_profile(self.folder, self.reaper_settings)
        if not bundle:
            results.add('reaper', 'fail', f'no installed Convolver.vst3 among {[str(path) for path in BUNDLES]}')
            return
        self.session = Session(self.reaper, self.folder, profile=profile, started=False)
        try:
            self.session.started()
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
            run([SCREENCAPTURE, '-x', pictures / f'screen-{name}.png'], timeout=PICTURE_WAIT)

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
            for device in sound.without(48000):
                # REAPER then runs at another rate, and the 48 kHz filters wait for theirs.
                self.results.add(
                    'sound.no-48000',
                    'info',
                    f'{device}, not 48000: what REAPER plays (not what it renders) may then run at '
                    'another rate, and the checks of Status in REAPER read "waiting"',
                )
        try:
            if self.reaper:
                self.part('reaper', self.in_reaper)
            else:
                self.results.add('reaper', 'skip', 'left out with --skip-reaper')
            if self.host_tool:
                self.host_part('host', self.own_host)
                self.host_part('remote', self.remote_host)
            else:
                self.results.add('host', 'skip', 'no --host-tool given')
        finally:
            # The hosts this started are stopped by now: Convolver's own files and the sound
            # devices' rates as they were, also when interrupted.
            # Both are put back before either is reported, and a Control-C that comes only
            # now does not cut the putting back short: nothing may come between.
            with undisturbed():
                try:
                    changed, failed = kept.restore()
                finally:
                    rates, rates_failed = sound.restore()
            if failed:
                self.results.add('settings.restored', 'fail', f"could not put back Convolver's own lists: {failed}")
            else:
                self.results.add(
                    'settings.restored',
                    'info',
                    f'put back as they were before the trial: {changed}' if changed else 'none had changed',
                )
            changed, failed = rates, rates_failed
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
        say(f'trial: finished ({counts}). Results: {self.results.path}')
        return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n', maxsplit=1)[0])
    parser.add_argument('--package', help='the unzipped package folder, holding bin/ and examples/')
    parser.add_argument(
        '--folder', required=True, help='the folder for everything the trial writes; it must not exist yet'
    )
    parser.add_argument('--reaper', help='the REAPER program (default: /Applications/REAPER.app)')
    parser.add_argument(
        '--skip-reaper',
        action='store_true',
        help='leave out the REAPER parts (with --host-filter, no package is needed)',
    )
    parser.add_argument('--window-tool', help='the compiled scripts/smoke/window_tool.swift (a Mac)')
    parser.add_argument('--host-tool', help='the compiled scripts/smoke/trial_host.m (a Mac)')
    parser.add_argument(
        '--host-filter',
        help="the 44.1 kHz filter dropped on the Audio Unit's window (default: the installed 44.1 kHz echo)",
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
        help="also take REAPER's window while it has another open, and the whole screen when REAPER does not "
        'answer; these can show other folders and windows, so this is for a test machine',
    )
    args = parser.parse_args(argv)
    if not args.skip_reaper or not args.host_filter:
        if not args.package:
            parser.error('--package is needed (all but --skip-reaper with --host-filter use it)')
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
        # The parts' own clean-up runs (the hosts stopped, the lists and the sound devices' rates
        # put back), and a second signal, as a closing terminal sends, does not cut it short.
        for later in signals:
            signal.signal(later, signal.SIG_IGN)
        raise KeyboardInterrupt('Control-C' if number == signal.SIGINT else f'signal {number}')

    for number in signals:
        signal.signal(number, interrupted)
    try:
        return Trial(args).main()
    except KeyboardInterrupt as error:
        say(f'trial: interrupted ({error}); what it had found is in {folder}')
        return 130


if __name__ == '__main__':
    sys.exit(main())
