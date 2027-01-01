#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The questions of the release smoke test that a script can answer in REAPER.

scripts/mac_smoke.sh runs one part at a time and asks the person only the
questions this could not answer (HOST-31, step 2 of
docs/project/plans/2026-12-28-unattended-smoke-test.md):

  previous  the published release, installed: the echo preset, Gain at
            -3 dB, a render and a saved project (B1, B1.window)
  upgrade   the new release opens that project (E1.version, E1, E1.window)
            and plays its own estimate of the gain, and bypassed (E2);
            then a preset of two filters to compare, through a save and a
            reopening (N.pair)
  ready     the new release on a track with the clip and no filter chosen,
            saved as the project the person opens for the steps by hand
            (script.project), so that those start at choosing a filter
  intel     REAPER under Rosetta with the Intel plug-ins: the VST3
            (H.intel, H2.version, H2.rate, H2) and the Audio Unit
            (H1.version, H1.rate, H1, H1.window)
  window    on Linux, where the plug-in shows its window through a program
            of its own inside the bundle: REAPER shows the window, that
            program runs from the installed bundle, a picture of the
            screen is kept, and the program ends when the window is closed
            (script.window.shown, script.window.closed). The package's
            upgrade in REAPER plays this part
            (scripts/smoke/package_upgrade.py); the Mac smoke test works
            the window in a host of its own (scripts/smoke/window_part.py)

REAPER runs as in the trial (scripts/smoke/trial.py): with settings of its
own, in a folder this makes, with only the installed Convolver.vst3 in
view; it is sent no key and nothing in it is pressed, so no permission to
control other programs is used. A REAPER that gives no answer is stopped
and asked nothing more, and the sound devices' sample rates are put back.

Each finding is one line of FOLDER/results.tsv: a key, then pass, fail,
skip or info, then the detail. A key that is one of the smoke test's
questions is the script's finding for that question; N.pair belongs to
part N and has no question; every other key begins "script.". Sound is
compared with the command-line tool's render of the same clip, or with
the clip itself for bypass, and the version, the sample rate and the
processor with what the plug-in itself wrote in the Convolver log for the
REAPER this started.

Two findings are about the run and not the candidate, and fail all the
same so that they are looked at: script.stopped (REAPER gave no answer
part-way and was stopped) and script.sound-restored (a sound device's
sample rate could not be put back).

Usage: reaper_part.py PART --package FOLDER --folder NEW_FOLDER --version V
           [--project FILE] [--reaper PROGRAM] [--window-tool PROGRAM]
"""

import argparse
import base64
import os
import plistlib
import re
import shutil
import signal
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import reaper_check
from trial import (
    BUNDLES,
    CLI,
    CLIP,
    ECHO,
    EXE,
    KeptSound,
    RefusedError,
    Results,
    Session,
    StoppedError,
    convolver_log,
    preset_of,
    private_profile,
    run,
    say,
    undisturbed,
    wav_peaks,
)

REPEAT_48 = Path('examples/repeat-48000-stereo')
PRESET_TOOL = Path(f'bin/convolver-preset{EXE}')
# Gain's range for a host, linear in decibels (the adapter contract's Settings).
GAIN_RANGE = (-100.0, 24.0)
SAVED_GAIN = -3.0
# Gain mode's second of three choices, as a host's normalized value.
ESTIMATED = 0.5
# REAPER's names for the two formats, in the order tried.
VST3_NAMES = ('VST3:Convolver', 'VST3: Convolver')
AU_NAMES = ('AU:Convolver', 'AU: Convolver')
# What reaper.GetOS() answers in an Intel REAPER on a Mac.
INTEL_REAPER = 'OSX64'
# The words the plug-in's Session line has for an Intel build.
INTEL_BUILD = '64-bit x86'
RATE = 48000
# How the plug-in's log names two filters loaded to compare.
PAIR_WORDS = 'Comparison: Slot A'
# What convolver-preset says of --bank in a release that has none.
NO_BANK = 'invalid option: --bank'
AU_BUNDLE = Path.home() / 'Library/Audio/Plug-Ins/Components/Convolver.component'
# In a track's saved state the Audio Unit's property list follows its length
# in this many bytes; the base64 lines written back are this long.
AU_LENGTH = 4
AU_LINE = 128
# What the Audio Unit's Status parameter reads while a filter plays; the
# VST3's Status is a sentence that begins "Filter loaded".
AU_ACTIVE = 'Active'
# Seconds REAPER has to list the Mac's Audio Units, and to write or take a
# track's saved state with a filter inside.
AU_WAIT = 120
# How the programs that show the plug-in's window on Linux are named, in the
# bundle beside the plug-in: convolver-window-qt6 and convolver-window-gtk4.
WINDOW_PROGRAM = 'convolver-window-'
# Seconds for the window's program to start, and to end once the window is
# closed; and the seconds it must then stay, which also lets it draw.
WINDOW_WAIT = 20
WINDOW_STAYS = 2


def normalized_gain(decibels):
    low, high = GAIN_RANGE
    return (decibels - low) / (high - low)


class Found(Results):
    """The findings, and which keys have one."""

    def __init__(self, path):
        super().__init__(path)
        self.keys = set()

    def add(self, key, result, detail=''):
        self.keys.add(key)
        return super().add(key, result, detail)


def audio_unit_state(saved, preset):
    """`saved`, a track's saved state as REAPER writes it, with its Audio
    Unit's own state replaced by the one in `preset` (an .aupreset's bytes).
    REAPER keeps an Audio Unit's state as base64 lines: a few numbers of its
    own, the length of a property list, that list (what the Audio Unit gave
    as its ClassInfo, which is what an .aupreset holds), and a little more.
    ValueError says what was found instead."""
    lines = saved.split('\n')
    first = next((at for at, line in enumerate(lines) if line.lstrip().startswith('<AU ')), None)
    if first is None:
        raise ValueError("the track's saved state holds no Audio Unit")
    last = next((at for at in range(first + 1, len(lines)) if lines[at].strip() == '>'), None)
    if last is None or last == first + 1:
        raise ValueError("the Audio Unit's saved state has no end or is empty")
    try:
        data = b''.join(base64.b64decode(line.strip(), validate=True) for line in lines[first + 1 : last])
    except ValueError as error:
        raise ValueError(f"the Audio Unit's saved state is not base64: {error}") from error
    begins = f'it begins {data[:72].hex()}'
    found = [at for at in (data.find(b'bplist00'), data.find(b'<?xml')) if at >= AU_LENGTH]
    if not found:
        raise ValueError(f"the Audio Unit's saved state holds no property list; {begins}")
    at = min(found)
    length = int.from_bytes(data[at - AU_LENGTH : at], 'little')
    if length <= 0 or at + length > len(data):
        raise ValueError(f'the number before the property list, {length}, is not its length; {begins}')
    try:
        settings = plistlib.loads(preset)
    except Exception as error:  # plistlib raises several kinds for a file that is no property list.
        raise ValueError(f'the preset is no property list: {error}') from error
    binary = data.startswith(b'bplist00', at)
    new = plistlib.dumps(settings, fmt=plistlib.FMT_BINARY if binary else plistlib.FMT_XML)
    data = data[: at - AU_LENGTH] + len(new).to_bytes(AU_LENGTH, 'little') + new + data[at + length :]
    text = base64.b64encode(data).decode('ascii')
    indent = lines[first + 1][: len(lines[first + 1]) - len(lines[first + 1].lstrip())]
    lines[first + 1 : last] = [indent + text[at : at + AU_LINE] for at in range(0, len(text), AU_LINE)]
    return '\n'.join(lines)


def playing(kind, status):
    """Whether Status, as REAPER reads it from the plug-in of this format,
    says a filter is loaded and plays."""
    return status == AU_ACTIVE if kind == 'Audio Unit' else status.startswith('Filter loaded')


def number_in(text):
    """The first number in a parameter's text, or None."""
    found = re.search(r'-?\d+(?:\.\d+)?', text.replace('\u2212', '-'))
    return float(found.group()) if found else None


class Part:
    def __init__(self, args):
        self.package = Path(args.package).resolve()
        self.folder = Path(args.folder).resolve()
        self.version = args.version
        self.project = Path(args.project).resolve() if args.project else None
        self.reaper = reaper_check.find_reaper(args.reaper)
        self.window_tool = args.window_tool
        self.settings = tuple(args.reaper_setting)
        self.results = Found(self.folder / 'results.tsv')
        self.cli = self.package / CLI
        self.session = None
        self.bundle = None
        try:
            self.log_start = convolver_log().stat().st_size
        except OSError:
            self.log_start = 0

    # -- the Convolver log -----------------------------------------------

    def log_lines(self):
        """What the Convolver log gained since this part began (all of it
        if it was emptied or rotated meanwhile)."""
        try:
            data = convolver_log().read_bytes()
        except OSError:
            return []
        start = self.log_start if len(data) >= self.log_start else 0
        return data[start:].decode('utf-8', errors='replace').splitlines()

    def own_lines(self, kind):
        """The lines the plug-in of `kind` ("VST3" or "Audio Unit") wrote
        from inside the REAPER this part started: (version, message)."""
        wanted = re.compile(
            r'Convolver (\S+) '
            + re.escape(kind)
            + r' #\d+ in [^(]+ \(process '
            + str(self.session.process.pid)
            + r'\): (.*)'
        )
        return [found.groups() for line in self.log_lines() if (found := wanted.search(line))]

    def version_check(self, key, kind, bundle):
        """The version the plug-in gave itself in this REAPER, and the file
        it says it was loaded from."""
        lines = self.own_lines(kind)
        sessions = [(version, message) for version, message in lines if message.startswith('Session: ')]
        if not sessions:
            return self.results.add(
                key,
                'fail',
                f'the Convolver log has no Session line from the {kind} in this REAPER ({len(lines)} line(s))',
            )
        version, message = sessions[-1]
        loaded = message.rsplit(' loaded from ', 1)[-1].rstrip('.') if ' loaded from ' in message else ''
        here = bool(loaded) and bundle is not None and bundle.resolve() in Path(loaded).resolve().parents
        # A build between releases adds the commit it was built from.
        expected = version == self.version or version.startswith(f'{self.version}+g')
        return self.results.check(
            key,
            expected and here,
            f'the {kind} in this REAPER says it is Convolver {version} (expected {self.version}), loaded from '
            f'{loaded or "a file it does not name"}' + ('' if here else f', which is not in {bundle}'),
        )

    def rate_check(self, key, kind, status):
        started = [message for _, message in self.own_lines(kind) if message.startswith('Started at ')]
        at_rate = bool(started) and started[-1].startswith(f'Started at {RATE} Hz')
        return self.results.check(
            key,
            # The Audio Unit's Status names no rate: Active says the filter suits the rate it runs at.
            at_rate and (playing(kind, status) if kind == 'Audio Unit' else f'{RATE} Hz' in status),
            f'Status: {status}; the log: {started[-1][:120] if started else "no Started line"}',
        )

    # -- sound -----------------------------------------------------------

    def render(self, name, channels=2):
        written = self.session.call('render', self.folder, name, RATE, channels, timeout=120)[0]
        return self.folder / f'{name}.wav' if written == 'yes' else None

    def expected(self, name, filter_file, *options):
        output = self.folder / f'{name}.wav'
        status, text = run(
            [self.cli, '--filter', filter_file, '--input', self.package / CLIP, '--output', output, *options]
        )
        return output if status == 0 else text

    def same(self, render, expected):
        """(whether the two are the same sound, what the comparison said)."""
        if render is None:
            return False, 'REAPER wrote no render'
        if not isinstance(expected, Path):
            return False, f'nothing to compare with: {expected}'
        outcome = reaper_check.compare(self.cli, render, expected)
        return outcome['match'], outcome['output']

    def heard(self, render):
        return render is not None and max(wav_peaks(render)[3]) > 0

    def gain_shown(self, track):
        return self.session.values('parameters', track).get('Gain', '').split('|')[0]

    def new_track(self, names, purpose):
        session = self.session
        session.call('new', RATE)
        track = session.call('track', self.package / CLIP, 2)[0]
        name, kind, count = session.call('fx', track, *names)
        self.results.add(f'script.plug-in.{purpose}', 'info', f'{name} ({kind}), {count} parameters')
        return track

    def bypass_check(self, track, name, wet, kind='VST3'):
        """Bypass as a person switches it in REAPER: Convolver's own Bypass
        parameter for the VST3, and REAPER's switch for the effect for the
        Audio Unit, which has no such parameter (its host owns bypass).
        While it is on, the render is the clip itself, which the filtered
        render is not; once it is off, the filtered sound again."""
        session = self.session
        clip = self.package / CLIP

        def switch(bypassed):
            if kind == 'VST3':
                session.call('set', track, 'Bypass', bypassed)
            else:
                session.call('enable', track, 1 - bypassed)

        if wet is None:
            return False, 'no filtered render to compare with'
        filtered = not self.same(wet, clip)[0]
        switch(1)
        bypassed, bypassed_said = self.same(self.render(f'{name}-bypassed'), clip)
        switch(0)
        back, back_said = self.same(self.render(f'{name}-bypass-off'), wet)
        by = "Convolver's Bypass parameter" if kind == 'VST3' else "REAPER's bypass of the effect"
        return filtered and bypassed and back, (
            f'the filtered render differs from the clip itself: {"yes" if filtered else "no"}; with {by} on, '
            f'against the clip itself: {bypassed_said}; off again, against the filtered render: {back_said}'
        )

    # -- part B: the published release saves a project -------------------

    def previous(self):
        results, session = self.results, self.session
        track = self.new_track(VST3_NAMES, 'previous')
        applied = session.call('preset', track, self.package / preset_of(ECHO))[0]
        status = session.settled(track)
        shown = session.call('set', track, 'Gain', f'{normalized_gain(SAVED_GAIN):.9f}')[0]
        wet = self.render('previous-echo')
        matches, said = self.same(
            wet, self.expected('previous-expected', self.package / ECHO / 'filter.cfg', '--gain-db', SAVED_GAIN)
        )
        results.check(
            'B1',
            applied == 'true' and status.startswith('Filter loaded') and matches,
            f'the echo preset applied {applied}; Status: {status}; the render against the command-line '
            f"tool's at {SAVED_GAIN} dB: {said}",
        )
        saved = session.call('save', self.project)[0]
        gain = number_in(self.gain_shown(track))
        results.check(
            'B1.window',
            gain is not None and abs(gain - SAVED_GAIN) < 0.05 and saved == 'yes',
            f'Gain set by REAPER reads {shown} and then {self.gain_shown(track)}; {self.project.name} saved: {saved}',
        )
        self.version_check('script.previous-version', 'VST3', self.bundle)

    # -- part F: a project left ready for the steps by hand --------------

    def ready(self):
        """The clip on a track with the installed Convolver on it and no
        filter chosen, saved for the person to open: the steps by hand start
        at choosing a filter, not at building a project."""
        results, session = self.results, self.session
        track = self.new_track(VST3_NAMES, 'ready')
        status = session.call('status', track)[0]
        saved = session.call('save', self.project)[0]
        results.check(
            'script.project',
            saved == 'yes' and self.project.is_file(),
            f'{self.project.name} saved: {saved}; the clip on one track with Convolver (VST3); Status: {status}',
        )
        self.version_check('script.ready-version', 'VST3', self.bundle)

    # -- part E: the new release opens that project ----------------------

    def upgrade(self):
        results, session = self.results, self.session
        opened = session.call('open', self.project, timeout=60)
        track = '0'
        status = session.settled(track)
        results.add('script.opened', 'info', f'{opened[0]}: {opened[1]} track(s); Status: {status}')
        self.version_check('E1.version', 'VST3', self.bundle)
        wet = self.render('upgrade-echo')
        matches, said = self.same(
            wet, self.expected('upgrade-expected', self.package / ECHO / 'filter.cfg', '--gain-db', SAVED_GAIN)
        )
        results.check(
            'E1',
            status.startswith('Filter loaded') and matches,
            f'Status: {status}; the render of the reopened project against the command-line '
            f"tool's at {SAVED_GAIN} dB: {said}",
        )
        shown = self.gain_shown(track)
        gain = number_in(shown)
        results.check('E1.window', gain is not None and abs(gain - SAVED_GAIN) < 0.05, f'Gain reads {shown}')

        mode = session.call('set', track, 'Gain mode', ESTIMATED)[0]
        estimated = self.render('upgrade-estimated')
        matches, said = self.same(
            estimated,
            self.expected('upgrade-estimated-expected', self.package / ECHO / 'filter.cfg', '--gain-db', 'auto'),
        )
        bypass, bypass_said = self.bypass_check(track, 'upgrade', estimated)
        results.check(
            'E2',
            'stimated' in mode and matches and bypass,
            f"Gain mode reads {mode}; the render against the command-line tool's with --gain-db auto: {said}; "
            f'{bypass_said}',
        )
        self.pair()

    def pair(self):
        """A preset of two filters to compare (EDGE-4), which only the
        preset tool and Convolver's window make: REAPER loads it, plays it
        and keeps it through a save and a reopening."""
        results, session = self.results, self.session
        preset = self.folder / 'pair.vstpreset'
        status, text = run(
            [
                self.package / PRESET_TOOL,
                '--bank',
                '--slot',
                f'A={self.package / ECHO / "filter.cfg"}',
                '--slot',
                f'B={self.package / REPEAT_48 / "filter.cfg"}',
                preset,
            ]
        )
        if status != 0:
            # A release from before EDGE-4 has no --bank; any other refusal is the tool's fault.
            state = 'skip' if NO_BANK in text else 'fail'
            return results.add('N.pair', state, f'convolver-preset --bank wrote no preset: {text}')

        def pairs():
            """What the plug-in has said so far of loads that hold both filters."""
            return [
                message[message.index(PAIR_WORDS) :].split(';')[0]
                for _, message in self.own_lines('VST3')
                if message.startswith('Request ') and PAIR_WORDS in message
            ]

        track = self.new_track(VST3_NAMES, 'pair')
        applied = session.call('preset', track, preset)[0]
        said = session.settled(track)
        first = self.render('pair-first')
        project = self.folder / 'pair.rpp'
        saved = session.call('save', project)[0]
        before = pairs()
        session.call('new', RATE)
        session.call('open', project, timeout=60)
        again_said = session.settled('0')
        same, compared = self.same(self.render('pair-reopened'), first or 'no first render')
        after = pairs()[len(before) :]
        return results.check(
            'N.pair',
            applied == 'true'
            and said.startswith('Filter loaded')
            and self.heard(first)
            and saved == 'yes'
            and again_said.startswith('Filter loaded')
            and same
            and bool(before)
            and bool(after),
            f'the preset of two filters applied {applied}; Status: {said}; saved {saved}; reopened, Status: '
            f'{again_said}; its render against the one before the save: {compared}; the log names both filters '
            f'in {len(before)} load(s) before the save and {len(after)} after the reopening'
            + (f', the last: {after[-1]}' if after else ''),
        )

    # -- the window on Linux, a program of its own ------------------------

    def window_programs(self):
        """The programs that the plug-in in this REAPER started for its
        window, read from /proc: [(process, the file it runs)]."""
        found = []
        for stat in Path('/proc').glob('[0-9]*/stat'):
            try:
                # "PID (NAME) STATE PARENT ...", and NAME may hold anything.
                parent = int(stat.read_text(encoding='utf-8', errors='replace').rsplit(')', 1)[1].split()[1])
                program = Path(os.readlink(stat.parent / 'exe'))
            except (OSError, IndexError, ValueError):
                continue
            if parent == self.session.process.pid and program.name.startswith(WINDOW_PROGRAM):
                found.append((int(stat.parent.name), program))
        return sorted(found)

    def window_programs_once(self, *, wanted, timeout=WINDOW_WAIT):
        """window_programs() once there are some (`wanted`) or none, or
        as they are when the time is up."""
        end = time.monotonic() + timeout
        while True:
            programs = self.window_programs()
            if bool(programs) == wanted or time.monotonic() >= end:
                return programs
            time.sleep(0.2)

    def screen_picture(self, name):
        """A picture of the whole screen, for a person to look at: what
        was kept, in words."""
        tool = shutil.which('import')
        if not tool:
            return "no picture: ImageMagick's import is not installed"
        picture = self.folder / f'{name}.png'
        status, text = run([tool, '-window', 'root', picture], timeout=60)
        return f'the screen is in {picture.name}' if status == 0 else f'no picture: import said {text}'

    def window(self):
        results, session = self.results, self.session
        if not sys.platform.startswith('linux'):
            return results.add(
                'script.window', 'skip', "the part for Linux, where the plug-in's window is a program of its own"
            )
        track = self.new_track(VST3_NAMES, 'window')
        applied = session.call('preset', track, self.package / preset_of(ECHO))[0]
        status = session.settled(track)
        session.call('show', track, '1')
        started = self.window_programs_once(wanted=True)
        time.sleep(WINDOW_STAYS)
        programs = self.window_programs()
        floating = session.call('shown', track)[1]
        picture = self.screen_picture('window')
        bundle = self.bundle.resolve()
        # One program, still the one that started, from inside the installed bundle.
        from_bundle = len(programs) == 1 and programs == started and bundle in programs[0][1].resolve().parents
        # A window that cannot be shown has a line of its own; the Session line names this run's folders.
        told = [
            message
            for _, message in self.own_lines('VST3')
            if 'window' in message.lower() and not message.startswith('Session: ')
        ]
        results.check(
            'script.window.shown',
            applied == 'true' and status.startswith('Filter loaded') and floating == 'true' and from_bundle,
            f'REAPER says the window is shown: {floating}; its program: '
            + ('; '.join(f'{program} (process {process})' for process, program in programs) or 'none is running')
            + ('' if programs == started else f', where {len(started)} had started')
            + ('' if from_bundle or not programs else f', which is not one program inside {bundle}')
            + f'; Status: {status}; {picture}'
            + (f'; the Convolver log: {" | ".join(told[-2:])}' if told else ''),
        )
        session.call('show', track, '0')
        left = self.window_programs_once(wanted=False)
        return results.check(
            'script.window.closed',
            not left,
            f'with the window closed, {len(left)} of its programs still ran after {WINDOW_WAIT} s'
            if left
            else "the window's program ended when REAPER closed the window",
        )

    # -- part H: the Intel plug-ins in REAPER under Rosetta --------------

    def one_format(self, names, kind, bundle, keys, load):
        """A new track with the plug-in of one format, the echo loaded by
        `load`, and the questions `keys` (version, rate, sound, bypass)."""
        results, session = self.results, self.session
        version_key, rate_key, sound_key, bypass_key = keys
        track = self.new_track(names, sound_key)
        loaded = load(track)
        status = session.settled(track)
        self.version_check(version_key, kind, bundle)
        self.rate_check(rate_key, kind, status)
        wet = self.render(f'intel-{sound_key}')
        matches, said = self.same(wet, self.expected(f'intel-{sound_key}-expected', self.package / ECHO / 'filter.cfg'))
        results.check(
            sound_key,
            playing(kind, status) and matches,
            f"{loaded}; Status: {status}; the render against the command-line tool's: {said}",
        )
        if bypass_key:
            bypass, bypass_said = self.bypass_check(track, f'intel-{sound_key}', wet, kind)
            results.check(bypass_key, playing(kind, status) and bypass, f'Status: {status}; {bypass_said}')

    def intel(self):
        results, session = self.results, self.session
        info = session.values('info')
        results.check(
            'H.intel',
            info.get('os') == INTEL_REAPER,
            f'REAPER {info.get("reaper")} says it runs as {info.get("os")} (an Intel REAPER says {INTEL_REAPER})',
        )

        def vst3_preset(track):
            return f'the echo preset applied {session.call("preset", track, self.package / preset_of(ECHO))[0]}'

        self.one_format(VST3_NAMES, 'VST3', self.bundle, ('H2.version', 'H2.rate', 'H2', None), vst3_preset)
        intel_build = any(INTEL_BUILD in message for _, message in self.own_lines('VST3'))
        results.add(
            'script.intel-build',
            'pass' if intel_build else 'fail',
            f'the VST3 in this REAPER {"says" if intel_build else "does not say"} it is built for {INTEL_BUILD}',
        )

        preset = self.folder / 'echo.aupreset'
        status, text = run([self.package / PRESET_TOOL, self.package / ECHO / 'filter.cfg', preset])
        if status != 0:
            for key in ('H1.version', 'H1.rate', 'H1', 'H1.window'):
                results.add(key, 'skip', f'convolver-preset wrote no Audio Unit preset: {text}')
            return

        def au_preset(track):
            # REAPER takes no .aupreset by name, so the preset's state goes
            # into the track's saved state, as a reopened project gives it.
            saved = self.folder / 'audio-unit-track.txt'
            session.call('state_to', track, saved, timeout=AU_WAIT)
            try:
                changed = audio_unit_state(saved.read_bytes().decode('utf-8'), preset.read_bytes())
            except ValueError as error:
                raise RefusedError(str(error)) from error
            saved.write_bytes(changed.encode('utf-8'))
            taken = session.call('state_from', track, saved, timeout=AU_WAIT)[0]
            status = session.settled(track)
            if not playing('Audio Unit', status):
                # This way in is the script's own: a person loads the filter instead.
                raise RefusedError(f"the preset put into the track's saved state loaded no filter ({taken}; {status})")
            return f"the Audio Unit preset put into the track's saved state, which REAPER took: {taken}"

        try:
            # REAPER lists Audio Units when it first shows its list of effects.
            session.call('list_effects', timeout=AU_WAIT)
            self.one_format(AU_NAMES, 'Audio Unit', AU_BUNDLE, ('H1.version', 'H1.rate', 'H1', 'H1.window'), au_preset)
        except RefusedError as error:
            for key in ('H1.version', 'H1.rate', 'H1', 'H1.window'):
                if key not in results.keys:
                    results.add(key, 'skip', f'REAPER would not do it by script: {error}')

    # -- the run ---------------------------------------------------------

    def main(self, part):
        results = self.results
        if not self.reaper:
            results.add('script.reaper', 'skip', 'REAPER was not found')
            return 0
        if reaper_check.reaper_running():
            results.add('script.reaper', 'skip', 'REAPER is running: quit it, and the script can answer next time')
            return 0
        profile, self.bundle = private_profile(self.folder, self.settings)
        if not self.bundle:
            results.add('script.reaper', 'skip', f'no installed Convolver.vst3 among {[str(path) for path in BUNDLES]}')
            return 0
        sound = KeptSound(self.window_tool)
        results.add(
            'script.sound',
            'info',
            f'the sound devices before: {sound.said()}'
            if self.window_tool
            else f'no --window-tool: the sound output is left at the {RATE} Hz REAPER asks it for',
        )
        answering = True
        try:
            try:
                self.session = Session(self.reaper, self.folder, profile=profile)
            except (RefusedError, StoppedError) as error:
                results.add('script.reaper', 'skip', f'REAPER did not start the script, and was stopped: {error}')
                return 0
            try:
                getattr(self, part)()
            except StoppedError as error:
                answering = False
                results.add(
                    'script.stopped',
                    'fail',
                    f'REAPER gave no answer and was stopped without being asked to save: {error}',
                )
            except RefusedError as error:
                results.add('script.refused', 'skip', f'REAPER refused a command, and the part ended there: {error}')
            except BaseException:
                # Interrupted (Control-C, the terminal closed): stop REAPER, ask it nothing.
                answering = False
                raise
            finally:
                quit_by_itself = self.session.close(ask=answering)
            if answering:
                results.add(
                    'script.quit', 'info', 'REAPER quit when asked' if quit_by_itself else 'REAPER had to be stopped'
                )
        finally:
            with undisturbed():
                changed, failed = sound.restore()
            if changed or failed:
                results.add(
                    'script.sound-restored',
                    'fail' if failed else 'info',
                    f'put back: {"; ".join(changed) or "nothing"}'
                    + (f'; could not put back: {"; ".join(failed)}' if failed else ''),
                )
        return 0


PARTS = ('previous', 'upgrade', 'ready', 'intel', 'window')


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n', maxsplit=1)[0])
    parser.add_argument('part', choices=PARTS)
    parser.add_argument('--package', required=True, help='the unzipped package folder, holding bin/ and examples/')
    parser.add_argument('--folder', required=True, help='the folder for what this writes; it must not exist yet')
    parser.add_argument('--version', required=True, help='the version the installed plug-in should give itself')
    parser.add_argument('--project', help='the project the previous and ready parts save and the upgrade part opens')
    parser.add_argument('--reaper', help='the REAPER program (default: /Applications/REAPER.app)')
    parser.add_argument('--window-tool', help='the compiled scripts/smoke/window_tool.swift (a Mac)')
    parser.add_argument(
        '--reaper-setting',
        action='append',
        default=[],
        metavar='KEY=VALUE',
        help="a line more for REAPER's own settings, such as a sound device on a machine that has none",
    )
    args = parser.parse_args(argv)
    package = Path(args.package)
    needed = (CLI, PRESET_TOOL, CLIP, preset_of(ECHO), ECHO / 'filter.cfg', REPEAT_48 / 'filter.cfg')
    missing = [str(path) for path in needed if not (package / path).exists()]
    if missing:
        print(f'reaper_part: {package} is not an unzipped package folder; missing: {", ".join(missing)}')
        return 2
    if args.part in ('previous', 'upgrade', 'ready') and not args.project:
        parser.error(f'--project is needed for the {args.part} part')
    if args.part == 'upgrade' and not Path(args.project).is_file():
        print(f'reaper_part: there is no project {args.project}')
        return 2
    folder = Path(args.folder)
    try:
        # Made here and new, so that nothing in it is anyone else's.
        folder.mkdir(parents=True)
    except FileExistsError:
        print(f'reaper_part: {folder} exists already; name a folder that does not, and this makes it')
        return 2
    except OSError as error:
        print(f'reaper_part: could not make {folder}: {error}')
        return 2

    signals = [getattr(signal, name) for name in ('SIGINT', 'SIGTERM', 'SIGHUP') if hasattr(signal, name)]

    def interrupted(number, _frame):
        # The clean-up runs (REAPER stopped, the sound devices' rates put back), and a
        # second signal, as a closing terminal sends, does not cut it short.
        for later in signals:
            signal.signal(later, signal.SIG_IGN)
        raise KeyboardInterrupt('Control-C' if number == signal.SIGINT else f'signal {number}')

    for number in signals:
        signal.signal(number, interrupted)
    try:
        return Part(args).main(args.part)
    except KeyboardInterrupt as error:
        say(f'reaper_part: interrupted ({error}); what it had found is in {folder}')
        return 130


if __name__ == '__main__':
    sys.exit(main())
