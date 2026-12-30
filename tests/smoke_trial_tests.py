#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for scripts/smoke/trial.py and reaper_part.py (HOST-31) without REAPER or a Mac.

The trial runs once on jrp's Mac, so these check anywhere what can be: the
WAV reading, the command exchange with scripts/reaper/serve.lua, and a whole
run against stand-ins for REAPER, the command-line tool, the window tool,
the trial's own host and macOS's screencapture. The parts of the release
smoke test that a script answers (reaper_part.py) run against a stand-in
REAPER that keeps its settings through a save and a reopening.
"""

import base64
import contextlib
import importlib.util
import io
import json
import os
import pathlib
import plistlib
import re
import shutil
import signal
import stat
import struct
import subprocess
import sys
import tempfile
import textwrap
import time
import unittest
import zipfile
from unittest import mock

sys.dont_write_bytecode = True
ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'scripts'))
SPEC = importlib.util.spec_from_file_location('smoke_trial', ROOT / 'scripts' / 'smoke' / 'trial.py')
trial = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(trial)
# reaper_part.py takes its helpers from a "trial" module of its own.
sys.path.insert(0, str(ROOT / 'scripts' / 'smoke'))
PART_SPEC = importlib.util.spec_from_file_location('smoke_reaper_part', ROOT / 'scripts' / 'smoke' / 'reaper_part.py')
reaper_part = importlib.util.module_from_spec(PART_SPEC)
PART_SPEC.loader.exec_module(reaper_part)
part_trial = sys.modules['trial']
WINDOW_SPEC = importlib.util.spec_from_file_location('smoke_window_part', ROOT / 'scripts' / 'smoke' / 'window_part.py')
window_part = importlib.util.module_from_spec(WINDOW_SPEC)
WINDOW_SPEC.loader.exec_module(window_part)
COMPARE_SPEC = importlib.util.spec_from_file_location(
    'smoke_window_compare', ROOT / 'scripts' / 'smoke' / 'window_compare.py'
)
window_compare = importlib.util.module_from_spec(COMPARE_SPEC)
COMPARE_SPEC.loader.exec_module(window_compare)
REHEARSAL_SPEC = importlib.util.spec_from_file_location('smoke_rehearsal', ROOT / 'scripts' / 'smoke' / 'rehearsal.py')
rehearsal = importlib.util.module_from_spec(REHEARSAL_SPEC)
REHEARSAL_SPEC.loader.exec_module(rehearsal)
UPGRADE_SPEC = importlib.util.spec_from_file_location(
    'smoke_package_upgrade', ROOT / 'scripts' / 'smoke' / 'package_upgrade.py'
)
package_upgrade = importlib.util.module_from_spec(UPGRADE_SPEC)
UPGRADE_SPEC.loader.exec_module(package_upgrade)

# A stand-in REAPER for serve.lua's commands: reads CONFIG from the script it
# is given, answers "ready" and then each command as REAPER would. A render
# is silent when the preset's name carries another rate than the render's,
# unless the effect is switched off. "show" notes in FAKE_COUNTER.closed
# whether Convolver's window is closed, where the stand-in window tool reads
# it, and with FAKE_REAPER_DIALOG a dialog comes up with the window. Given -cfgfile, it lists the plug-ins in the
# folder that reaper.ini names in a cache beside it, as REAPER does (and one
# more with FAKE_REAPER_SCANS=more). FAKE_REAPER=exit quits before
# answering and FAKE_REAPER=slow takes a minute to; FAKE_REAPER_HANGS and
# FAKE_REAPER_DIES name a command at which it stops answering or exits.
# With FAKE_REAPER_SETS_RATE a render leaves the sound device at its rate,
# where the stand-in window tool reads it.
FAKE_REAPER = textwrap.dedent(
    r"""
    #!/usr/bin/env python3
    import os, re, struct, sys, time
    if os.environ.get('FAKE_REAPER') == 'exit':
        sys.exit(3)
    if os.environ.get('FAKE_REAPER') == 'slow':
        time.sleep(60)
    text = open(sys.argv[-1], encoding='utf-8').read()
    config = dict(re.findall(r'^  (\w+) = "(.*)",$', text, re.MULTILINE))
    if '-cfgfile' in sys.argv:
        ini = sys.argv[sys.argv.index('-cfgfile') + 1]
        scanned = re.search(r'^vstpath64=(.*)$', open(ini, encoding='utf-8').read(), re.MULTILINE).group(1)
        names = sorted(os.listdir(scanned)) + (['Other.vst3'] if os.environ.get('FAKE_REAPER_SCANS') == 'more' else [])
        with open(os.path.join(os.path.dirname(ini), 'reaper-vstplugins64.ini'), 'w', encoding='utf-8') as cache:
            cache.write('[vstcache]\n' + ''.join(name + '=00,1{ID,' + name[:-5] + ' (Convolver)\n' for name in names))
    assert 'function commands.render' in text, 'serve.lua is not in the script'

    def answer(number, state, *values):
        with open(config['answer'] + '.partial', 'w', encoding='utf-8') as file:
            file.write('\t'.join([str(number), state, *values]) + '\n')
        os.replace(config['answer'] + '.partial', config['answer'])

    def wav(path, rate, channels, level):
        frames = rate // 100
        data = struct.pack('<' + 'h' * frames * channels, *([level] * frames * channels))
        header = struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(data), b'WAVE', b'fmt ', 16, 1, channels, rate,
                             rate * channels * 2, channels * 2, 16, b'data', len(data))
        open(path, 'wb').write(header + data)

    preset, enabled = '', True

    def gain():
        try:
            return open(os.environ['FAKE_COUNTER'] + '.gain').read()
        except (KeyError, FileNotFoundError):
            return '0.0'

    answer(0, 'ok', 'ready')
    while True:
        try:
            line = open(config['command'], encoding='utf-8').read().rstrip('\n')
        except FileNotFoundError:
            time.sleep(0.01)
            continue
        os.remove(config['command'])
        number, verb, *arguments = line.split('\t')
        if verb == os.environ.get('FAKE_REAPER_DIES'):
            sys.exit(9)
        if verb == os.environ.get('FAKE_REAPER_HANGS'):
            time.sleep(600)
        if verb == 'info':
            answer(number, 'ok', 'reaper=7.0/fake', 'os=Fake', 'device_rate=48000', 'device_block=512',
                   'device_output=None')
        elif verb == 'track':
            answer(number, 'ok', '0', '20.000000')
        elif verb == 'fx':
            answer(number, 'ok', 'VST3: Convolver (Convolver)', 'VST3', '9')
        elif verb == 'preset':
            preset = os.path.basename(arguments[1])
            answer(number, 'ok', 'true')
        elif verb == 'status':
            answer(number, 'ok', 'Filter loaded: 48000 Hz, 2 in, 6 out.' if 'crossover' in preset else
                   'Filter loaded: 48000 Hz, 2 in, 2 out.')
        elif verb == 'parameters':
            answer(number, 'ok', 'Gain=' + gain() + '|0.806451619', 'Gain mode=Manual|0.000000000',
                   'Mix=100|1.000000000', 'Bypass=normal|0.000000000')
        elif verb == 'set':
            if arguments[1] == 'Gain' and 'FAKE_COUNTER' in os.environ:
                open(os.environ['FAKE_COUNTER'] + '.gain', 'w').write('-69.0' if arguments[2] == '0.25' else '0.0')
            answer(number, 'ok', '-69.0' if arguments[2] == '0.25' else '0.0')
        elif verb == 'enable':
            enabled = arguments[1] == '1'
            answer(number, 'ok', str(enabled).lower())
        elif verb == 'render':
            folder, name, rate, channels = arguments
            rated = re.search(r'-(\d+)-', preset)
            silent = enabled and rated and rated.group(1) != rate
            wav(os.path.join(folder, name + '.wav'), int(rate), int(channels), 0 if silent else 8000)
            if 'FAKE_REAPER_SETS_RATE' in os.environ:
                open(os.environ['FAKE_COUNTER'] + '.rate', 'w').write(rate)
            answer(number, 'ok', 'yes')
        elif verb == 'save':
            open(arguments[0], 'w').write('project')
            answer(number, 'ok', 'yes', '0')
        elif verb == 'open':
            preset = 'echo-48000-stereo.vstpreset'
            answer(number, 'ok', arguments[0], '1')
        elif verb == 'undo_name':
            answer(number, 'ok', 'Add FX: Track 1: Convolver', '')
        elif verb == 'shown':
            answer(number, 'ok', 'true', 'true')
        elif verb == 'stop':
            answer(number, 'ok', 'play_state=1', 'device_rate=48000', 'master=0.500000,0.500000')
        elif verb == 'quit':
            answer(number, 'ok')
            sys.exit(0)
        elif verb == 'show':
            if 'FAKE_COUNTER' in os.environ:
                closed = os.environ['FAKE_COUNTER'] + '.closed'
                if arguments[1] == '0':
                    open(closed, 'w').write('closed')
                elif os.path.exists(closed):
                    os.remove(closed)
                if arguments[1] == '1' and 'FAKE_REAPER_DIALOG' in os.environ:
                    open(os.environ['FAKE_COUNTER'] + '.dialog', 'w').write('open')
            answer(number, 'ok')
        elif verb in ('new', 'mute', 'play', 'undo', 'redo'):
            answer(number, 'ok', '1')
        else:
            answer(number, 'error', 'no command named ' + verb)
    """
).lstrip()

# A stand-in convolver: --compare says the files match when both are silent
# or neither is, and --filter writes the input as the output.
# Every test's folder has "48" and "96" in its name, between letters, as a
# random name can: a stand-in host that reads a filter's sample rate from its
# name must read it from the filter's own name and not from the folders above
# it (Lint on main, run 5043: a folder named tmpx8m48dv6 made the 44.1 kHz echo
# pass for a 48 kHz filter).
RATES_IN_A_NAME = 'tmp-m48d-k96x-'
FAKE_CLI = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import shutil, sys
    if sys.argv[1] == '--compare':
        same = any(open(sys.argv[2], 'rb').read()[44:]) == any(open(sys.argv[3], 'rb').read()[44:])
        print('Match: no sample differs.' if same else 'Different: samples differ.')
        sys.exit(0 if same else 1)
    arguments = dict(zip(sys.argv[1::2], sys.argv[2::2]))
    shutil.copyfile(arguments['--input'], arguments['--output'])
    """
).lstrip()

# A stand-in window tool: each "windows" call lists one window more than the
# last, up to FAKE_WINDOWS (2: REAPER's own and the one it then shows, which
# is hidden once REAPER has closed it), at the level REAPER floats a
# plug-in's window on a Mac (1, or FAKE_LEVEL), and one more while
# FAKE_COUNTER.dialog exists; once the stand-in host of the trial has
# started, the one window of that. "permissions" says pictures are allowed
# (FAKE_SCREEN=no: not). "sound" names one output device at the rate in
# FAKE_COUNTER.rate (44100 without it), which "sound-rate" sets. It has no
# command that reads or works another program's window.
FAKE_WINDOW_TOOL = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import os, sys
    command = sys.argv[1]
    if command == 'permissions':
        print('screen=' + os.environ.get('FAKE_SCREEN', 'yes'))
    elif command == 'windows':
        counter = os.environ['FAKE_COUNTER']
        if os.path.exists(counter + '.host'):
            print('5\\t0\\ton-screen\\t0,0,560,583\\tConvolver trial host')
            sys.exit(0)
        count = int(open(counter).read()) + 1 if os.path.exists(counter) else 1
        count = min(count, int(os.environ.get('FAKE_WINDOWS', '2')))
        open(counter, 'w').write(str(count))
        for number in range(1, count + 1):
            hidden = number == count and os.path.exists(counter + '.closed')
            print(f'{number}\\t{os.environ.get("FAKE_LEVEL", "1")}\\t{"hidden" if hidden else "on-screen"}'
                  f'\\t0,0,{600 + number},400\\tConvolver')
        if os.path.exists(counter + '.dialog'):
            print('900\\t0\\ton-screen\\t0,0,500,300\\tOpen')
    elif command in ('sound', 'sound-rate'):
        rate = os.environ['FAKE_COUNTER'] + '.rate'
        was = open(rate).read() if os.path.exists(rate) else '44100'
        if command == 'sound':
            offered = os.environ.get('FAKE_RATES', '44100,48000,96000')
            print(f'output\\t73\\t{was}\\tSpeakers\\t' + offered)
            if os.environ.get('FAKE_INPUT') == 'same':
                # One device that is the default output and the default input.
                print(f'input\\t73\\t{was}\\tSpeakers\\t' + offered)
        else:
            open(rate, 'w').write(sys.argv[3])
            open(rate + '.set', 'a').write(sys.argv[2] + '\\n')
            print(f'device {sys.argv[2]}: was {was} Hz, now {sys.argv[3]} Hz (status 0)')
    else:
        print('window_tool: no command named', command)
        sys.exit(2)
    """
).lstrip()

# A stand-in for trial_host: says READY and then answers each command on its
# standard input as the host does, keeping what a window would: the filter
# dropped on it (loaded when its path or the list names the rate the unit
# runs at, 44100 at first), the Gain box (Return sets what was typed, Escape
# drops it) and Gain mode. Each command joins FAKE_COUNTER.commands, and a
# dropped file joins the list in FAKE_RECENT, as a filter chosen in
# Convolver's window joins Recent Filters. FAKE_HOST=exit ends before READY;
# FAKE_HOST_HANGS and FAKE_HOST_REFUSES name a command it gives no answer to
# or refuses; a dropped path that holds FAKE_PAUSE_AT is noted in
# FAKE_COUNTER.paused and then takes a minute. After the command
# FAKE_OUT_OF_SIGHT_AFTER names, its window is out of sight and it refuses
# to read it. With FAKE_KEYS_NEED=responder a key sent by way of the window
# changes nothing. It ends when its input does.
FAKE_HOST = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import os, re, sys, time

    def named(path):
        # The part of a path that names the filter: an example's folder for
        # its filter.cfg, otherwise the file alone. Never the folders above.
        folder, name = os.path.split(path)
        return os.path.basename(folder) + '/' + name if name == 'filter.cfg' else name

    counter = os.environ['FAKE_COUNTER']
    if os.environ.get('FAKE_HOST') == 'exit':
        print('trial_host: cannot instantiate the unit', flush=True)
        sys.exit(2)
    remote = '--out-of-process' in sys.argv
    open(counter + '.host', 'w').write('started')
    print('making the unit', sys.argv[1], 'out of process' if remote else 'in process')
    print('READY pid=' + str(os.getpid()), flush=True)  # fake-trial-host
    state = {'filter': '', 'rate': '44100', 'gain': '0', 'typed': None, 'mode': 'Manual', 'route': 'window',
             'sight': True}
    deaf = lambda: state['route'] != os.environ.get('FAKE_KEYS_NEED', state['route'])

    def status():
        if not state['filter']:
            return 'No filter'
        rates = re.findall(r'(?<![0-9])(44100|48000|96000|48|96)(?![0-9])', named(state['filter']))
        rates = {rate if len(rate) > 2 else rate + '000' for rate in rates}
        # A host that plays shows Mismatch; the trial's own, which plays
        # nothing, showed "Waiting for host" on a Mac (28 December 2026).
        return 'Loaded' if state['rate'] in rates else os.environ.get('FAKE_STATUS_AT_WRONG_RATE', 'Mismatch')

    for line in sys.stdin:
        number, command, *arguments = line.rstrip('\\n').split('\\t')
        with open(counter + '.commands', 'a') as file:
            file.write(command + '\\n')
        problem = None
        if command == os.environ.get('FAKE_HOST_HANGS'):
            time.sleep(600)
        if command == os.environ.get('FAKE_HOST_REFUSES') or (remote and command != 'quit'):
            problem = 'the window shows no control labelled ' + ' '.join(arguments)
        elif (command == 'value' and arguments[0] == 'Status' and state['filter']
              and state['rate'] == os.environ.get('FAKE_HOST_REFUSES_STATUS_AT')):
            problem = 'the window shows no control labelled Status'
        elif command in ('tree', 'value', 'picture') and not state['sight']:
            problem = 'not in sight: the window is covered'
        elif command == 'sight':
            print('in sight: ' + ('yes' if state['sight'] else 'no') + '; key window: no')
        elif command == 'keys':
            state['route'] = arguments[0]
        elif command == 'tree':
            print('\\n'.join(['AXWindow title="Convolver trial host"']
                             + ['  AXStaticText value="' + os.path.basename(state['filter']) + '"'] * 6))
        elif command == 'value':
            box = state['gain'] if state['typed'] is None else state['typed']
            print({'Status': status(), 'Filter': os.path.basename(state['filter']), 'Gain (dB)': box,
                   'Gain mode': state['mode']}.get(arguments[0], ''))
        elif command == 'choose' and arguments[0] == 'Gain mode':
            state['mode'] = arguments[1]
        elif command in ('type', 'key') and deaf():
            pass
        elif command == 'type':
            state['typed'] = arguments[0]
        elif command == 'key':
            if arguments[0] == 'return' and state['typed'] is not None:
                state['gain'] = state['typed']
            state['typed'] = None
        elif command == 'drop':
            if 'FAKE_RECENT' in os.environ:
                open(os.environ['FAKE_RECENT'], 'a').write(arguments[0] + '\\n')
            if os.environ.get('FAKE_PAUSE_AT', 'no pause') in arguments[0]:
                open(counter + '.paused', 'w').write(arguments[0])
                time.sleep(60)
            state['filter'] = arguments[0]
        elif command == 'parameters':
            print('Gain=' + state['gain'])
            print('Gain mode=' + ('0' if state['mode'] == 'Manual' else '1'))
        elif command == 'rate':
            state['rate'] = arguments[0]
        elif command == 'picture':
            open(arguments[0], 'wb').write(b'picture')
            print(os.path.basename(arguments[0]) + ': 7 bytes')
        print(f'== {number} failed: {problem}' if problem else f'== {number} ok', flush=True)
        if command == os.environ.get('FAKE_OUT_OF_SIGHT_AFTER'):
            state['sight'] = False
        if command == 'quit':
            sys.exit(0)
    """
).lstrip()

# Stand-ins for what smoke_trial.sh runs: curl copies a fetched script from
# this checkout (and refuses another commit) or the package ZIP of the test,
# and xcrun "compiles" a tool into the stand-in of that name.
FAKE_CURL = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import os, shutil, sys
    url = next(argument for argument in sys.argv[1:] if argument.startswith('https://'))
    output = sys.argv[sys.argv.index('-o') + 1]
    if url.startswith('https://raw.githubusercontent.com/jrp2014/convolver/abc123/scripts/'):
        shutil.copyfile(os.path.join(os.environ['FAKE_SCRIPTS'], url.split('/scripts/', 1)[1]), output)
    elif url.endswith('/releases/download/v0.0.0/Convolver-0.0.0-macos-' + os.uname().machine + '.zip'):
        shutil.copyfile(os.environ['FAKE_PACKAGE'], output)
    else:
        print('curl: (22) The requested URL returned error: 404', url)
        sys.exit(22)
    """
).lstrip()
FAKE_XCRUN = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import os, shutil, sys
    assert sys.argv[1:4] in (['swiftc', '-O', '-o'], ['clang', '-fobjc-arc', '-O']), sys.argv
    output = sys.argv[sys.argv.index('-o') + 1]
    source = next(argument for argument in sys.argv if argument.endswith(('.swift', '.m')))
    shutil.copyfile(os.path.join(os.environ['FAKE_TOOLS'], os.path.splitext(os.path.basename(source))[0]), output)
    os.chmod(output, 0o755)
    """
).lstrip()

# caffeinate runs the trial; with FAKE_STRAY, files that are not the trial's
# are in its folder once it has run.
FAKE_CAFFEINATE = textwrap.dedent(
    """
    #!/bin/sh
    shift
    "$@"
    status=$?
    if [ -n "$FAKE_STRAY" ]; then
      echo stray >"$FAKE_STRAY/stray.txt"
      mkdir -p "$FAKE_STRAY/results/pictures"
      echo stray >"$FAKE_STRAY/results/pictures/stray.txt"
      ln -s "$FAKE_STRAY/stray.txt" "$FAKE_STRAY/results/pictures/link.png"
      ln -s "$FAKE_STRAY/stray.txt" "$FAKE_STRAY/results/link.rpp"
    fi
    exit $status
    """
).lstrip()

FAKE_SCREENCAPTURE = "#!/usr/bin/env python3\nimport sys\nopen(sys.argv[-1], 'wb').write(b'picture')\n"
FAKE_SIPS = "#!/usr/bin/env python3\nprint('pixelWidth: 10 pixelHeight: 10')\n"


def executable(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding='utf-8')
    path.chmod(path.stat().st_mode | stat.S_IXUSR)
    return path


def make_package(package):
    """What the trial reads of an unzipped package, with a stand-in convolver."""
    for example in (trial.ECHO, trial.ECHO_44, trial.REPEAT):
        for path in (trial.preset_of(example), example / 'filter.cfg'):
            (package / path).parent.mkdir(parents=True, exist_ok=True)
            (package / path).write_bytes(b'x')
    for path in (trial.CROSSOVER / 'filter.cfg', trial.CROSSOVER / 'first-use-crossover.vstpreset'):
        (package / path).parent.mkdir(parents=True, exist_ok=True)
        (package / path).write_bytes(b'x')
    (package / trial.CLIP).parent.mkdir(parents=True, exist_ok=True)
    wav(package / trial.CLIP, 1, 16, (8000, 8000))
    executable(package / trial.CLI, FAKE_CLI)
    return package


def wav(path, form, bits, samples, *, channels=2, extensible=False):
    """A WAV file of interleaved `samples`, PCM (form 1) or float (form 3)."""
    code = {(1, 16): 'h', (1, 32): 'i', (3, 32): 'f'}.get((form, bits))
    if code:
        data = struct.pack(f'<{len(samples)}{code}', *samples)
    else:
        data = b''.join(int(sample).to_bytes(3, 'little', signed=True) for sample in samples)
    width = bits // 8
    fmt = struct.pack(
        '<HHIIHH', 0xFFFE if extensible else form, channels, 48000, 48000 * channels * width, channels * width, bits
    )
    if extensible:
        fmt += struct.pack('<HHIH14s', 22, bits, 3, form, b'\x00\x00\x00\x00\x10\x00\x80\x00\x00\xaa\x00\x38\x9b\x71')
    chunks = b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'odd ' + struct.pack('<I', 1) + b'x\0'
    chunks += b'data' + struct.pack('<I', len(data)) + data
    path.write_bytes(b'RIFF' + struct.pack('<I', 4 + len(chunks)) + b'WAVE' + chunks)
    return path


class Entry(unittest.TestCase):
    def test_it_fetches_files_that_exist_and_all_the_trial_reads(self):
        text = (ROOT / 'scripts' / 'smoke_trial.sh').read_text(encoding='utf-8')
        names = re.search(r'^for name in (.+); do$', text, re.MULTILINE).group(1).split()
        for name in names:
            self.assertTrue((ROOT / 'scripts' / name).is_file(), name)
        # trial.py imports reaper_check from the folder above its own and
        # reads the two ReaScripts from reaper/ beside that.
        self.assertEqual(
            set(names),
            {
                'reaper_check.py',
                'reaper/common.lua',
                'reaper/serve.lua',
                'smoke/trial.py',
                'smoke/window_tool.swift',
                'smoke/trial_host.m',
            },
        )

    def test_it_needs_a_commit(self):
        result = subprocess.run(
            ['bash', str(ROOT / 'scripts' / 'smoke_trial.sh')], capture_output=True, text=True, check=False
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn('usage: bash smoke_trial.sh COMMIT [FOLDER]', result.stderr)


class EntryRun(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix=RATES_IN_A_NAME)
        self.addCleanup(self.directory.cleanup)
        base = pathlib.Path(self.directory.name)
        self.base = base
        # The release's ZIP holds bin/ and examples/ at its top.
        package = make_package(base / 'package')
        with zipfile.ZipFile(base / 'package.zip', 'w') as archive:
            for path in sorted(package.rglob('*')):
                if path.is_file():
                    archive.write(path, path.relative_to(package))
        for name, text in (
            ('curl', FAKE_CURL),
            ('xcrun', FAKE_XCRUN),
            ('sw_vers', '#!/bin/sh\necho ProductVersion: 26.0\n'),
            ('pgrep', '#!/bin/sh\nexit 1\n'),
            ('open', '#!/bin/sh\nexit 0\n'),
            ('caffeinate', FAKE_CAFFEINATE),
        ):
            executable(base / 'stubs' / name, text)
        (base / 'home' / '.vst3' / 'Convolver.vst3').mkdir(parents=True)
        (base / 'Convolver.log').write_text('before the run\n', encoding='utf-8')
        executable(base / 'tools' / 'window_tool', FAKE_WINDOW_TOOL)
        executable(base / 'tools' / 'trial_host', FAKE_HOST)
        self.environment = {
            'PATH': f'{base / "stubs"}{os.pathsep}{os.environ["PATH"]}',
            'HOME': str(base / 'home'),
            'FAKE_SCRIPTS': str(ROOT / 'scripts'),
            'FAKE_PACKAGE': str(base / 'package.zip'),
            'FAKE_TOOLS': str(base / 'tools'),
            'FAKE_COUNTER': str(base / 'counter'),
            'CONVOLVER_LOG': str(base / 'Convolver.log'),
            'CONVOLVER_TRIAL_REAPER': str(executable(base / 'REAPER', FAKE_REAPER)),
            'CONVOLVER_TRIAL_VERSION': '0.0.0',
        }

    def run_script(self, commit='abc123', folder='out', **extra):
        return subprocess.run(
            ['bash', str(ROOT / 'scripts' / 'smoke_trial.sh'), commit, folder],
            cwd=self.base,
            env={**self.environment, **extra},
            capture_output=True,
            text=True,
            check=False,
        )

    def test_a_run_leaves_a_zip_of_its_own_results_and_nothing_else(self):
        result = self.run_script(CONVOLVER_TRIAL='script-only', FAKE_STRAY=str(self.base / 'out'))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('The trial ended with status 0.', result.stdout)
        with zipfile.ZipFile(self.base / 'out' / 'trial-results.zip') as archive:
            names = sorted(archive.namelist())
            results = archive.read('results/trial-results.tsv').decode('utf-8')
            log = archive.read('trial-log.txt').decode('utf-8')
        # Neither the sound, the package, the tools, REAPER's settings nor
        # what something else left in the folder.
        self.assertEqual(
            names,
            [
                'results/convolver-log.txt',
                'results/rates.rpp',
                'results/reaper-serve.log',
                'results/serve-at-quit.rpp',
                'results/trial-results.tsv',
                'trial-log.txt',
            ],
        )
        self.assertIn(f'holding {len(names)} file(s)', log)
        self.assertIn('rates.48000\tpass', results)
        self.assertIn('reaper.profile\tpass', results)
        self.assertIn('window\tskip', results)
        self.assertIn('host\tskip', results)
        self.assertTrue(any(self.base.glob('out/results/*.wav')))
        self.assertTrue((self.base / 'out' / 'stray.txt').exists())
        self.assertTrue((self.base / 'out' / 'results' / 'reaper-profile' / 'reaper.ini').exists())
        # REAPER was given settings of its own, and the home folder has none.
        self.assertFalse((self.base / 'home' / 'Library' / 'Application Support' / 'REAPER').exists())
        self.assertFalse((self.base / 'home' / '.config').exists())

    def test_a_folder_that_exists_is_left_alone(self):
        out = self.base / 'out'
        out.mkdir()
        (out / 'mine.txt').write_text('mine', encoding='utf-8')
        (out / 'trial-results.zip').write_bytes(b'mine')
        for folder in ('out', 'out/'):
            result = self.run_script(CONVOLVER_TRIAL='script-only', folder=folder)
            self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
            self.assertIn('exists already', result.stderr)
            self.assertEqual(sorted(path.name for path in out.iterdir()), ['mine.txt', 'trial-results.zip'])
            self.assertEqual((out / 'trial-results.zip').read_bytes(), b'mine')
        # A link to a folder is not a new folder either.
        (self.base / 'link').symlink_to(out)
        result = self.run_script(CONVOLVER_TRIAL='script-only', folder='link')
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertEqual(sorted(path.name for path in out.iterdir()), ['mine.txt', 'trial-results.zip'])

    def test_a_folder_named_from_where_it_is_run_with_a_space(self):
        result = self.run_script(CONVOLVER_TRIAL='script-only', folder='a folder')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        with zipfile.ZipFile(self.base / 'a folder' / 'trial-results.zip') as archive:
            self.assertIn('results/trial-results.tsv', archive.namelist())

    def test_the_whole_script_asks_macos_for_no_permission(self):
        text = (ROOT / 'scripts' / 'smoke_trial.sh').read_text(encoding='utf-8')
        self.assertNotIn('permissions ask', text)
        self.assertNotIn('exit 3', text)
        # Without the permission for pictures of other programs it still runs, and leaves those out.
        result = self.run_script(FAKE_SCREEN='no')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('screen=no', result.stdout)
        with zipfile.ZipFile(self.base / 'out' / 'trial-results.zip') as archive:
            names = archive.namelist()
            results = archive.read('results/trial-results.tsv').decode('utf-8')
        for name in (
            'results/host-output.txt',
            'results/remote-output.txt',
            'results/pictures/host-opened.png',
            'results/trees/host-filter.txt',
        ):
            self.assertIn(name, names)
        self.assertEqual([name for name in names if 'pictures/window-' in name or 'pictures/remote-' in name], [])
        self.assertIn('window.picture.opened\tskip', results)
        self.assertIn('host.keys.return-sets\tpass', results)
        self.assertNotIn('\tfail\t', results)

    def test_control_c_in_the_terminal_still_puts_the_sound_rate_and_the_lists_back(self):
        # A terminal's Control-C goes to every program of the command at once: the shell, the
        # one that copies the output to the log, and the trial, which must still put back what
        # it keeps though it can no longer print.
        recent = self.base / 'recent-filters.txt'
        recent.write_text('/music/mine.cfg\n', encoding='utf-8')
        rate = self.base / 'counter.rate'
        process = subprocess.Popen(
            ['bash', str(ROOT / 'scripts' / 'smoke_trial.sh'), 'abc123', 'out'],
            cwd=self.base,
            env={
                **self.environment,
                'FAKE_REAPER_SETS_RATE': '1',
                'FAKE_PAUSE_AT': 'echo-44100',
                'FAKE_RECENT': str(recent),
            },
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            start_new_session=True,
        )
        paused = self.base / 'counter.paused'
        end = time.monotonic() + 120
        while not paused.exists() and process.poll() is None and time.monotonic() < end:
            time.sleep(0.05)
        try:
            self.assertTrue(paused.exists(), 'the trial did not reach the filter dropped on the window')
            self.assertNotEqual(rate.read_text(encoding='utf-8'), '44100')
            self.assertEqual(len(recent.read_text(encoding='utf-8').splitlines()), 2)
        finally:
            os.killpg(process.pid, signal.SIGINT)
        process.communicate(timeout=90)
        # The trial outlives the shell's pipeline by a moment: wait for what it records last.
        results = self.base / 'out' / 'results' / 'trial-results.tsv'
        end = time.monotonic() + 60
        while 'sound.restored' not in results.read_text(encoding='utf-8') and time.monotonic() < end:
            time.sleep(0.1)
        text = results.read_text(encoding='utf-8')
        self.assertIn('sound.restored\tinfo\tput back to the sample rate it had before the trial', text)
        self.assertEqual(rate.read_text(encoding='utf-8'), '44100')
        self.assertEqual(recent.read_text(encoding='utf-8'), '/music/mine.cfg\n')
        listing = subprocess.run(['ps', '-eo', 'args'], capture_output=True, text=True, check=False).stdout
        self.assertEqual([line for line in listing.splitlines() if str(self.base) in line], [])

    def test_a_commit_or_a_release_that_is_not_there_runs_nothing(self):
        result = self.run_script(commit='other')
        self.assertEqual(result.returncode, 2)
        self.assertIn('Could not fetch scripts/reaper_check.py from other. Nothing was run.', result.stdout)
        shutil.rmtree(self.base / 'out')
        result = self.run_script(CONVOLVER_TRIAL='script-only', CONVOLVER_TRIAL_VERSION='9.9.9')
        self.assertEqual(result.returncode, 2)
        self.assertIn('from the releases page. Nothing was run.', result.stdout)


class Wav(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix=RATES_IN_A_NAME)
        self.addCleanup(self.directory.cleanup)
        self.base = pathlib.Path(self.directory.name)

    def test_each_format_a_host_or_the_tool_writes(self):
        cases = (
            (1, 16, (16384, 0, -8192, 0), False),
            (1, 24, (4194304, 0, -2097152, 0), False),
            (1, 32, (1073741824, 0, -536870912, 0), False),
            (3, 32, (0.5, 0.0, -0.25, 0.0), False),
            (1, 24, (4194304, 0, -2097152, 0), True),
        )
        for form, bits, samples, extensible in cases:
            path = wav(self.base / f'{form}-{bits}-{extensible}.wav', form, bits, samples, extensible=extensible)
            rate, channels, frames, peaks = trial.wav_peaks(path)
            self.assertEqual((rate, channels, frames), (48000, 2, 2))
            self.assertAlmostEqual(peaks[0], 0.5)
            self.assertEqual(peaks[1], 0)

    def test_what_is_not_a_wav_is_refused(self):
        path = self.base / 'not.wav'
        path.write_bytes(b'RIFF\0\0\0\0WAVE')
        with self.assertRaises(ValueError):
            trial.wav_peaks(path)
        path.write_bytes(b'something else')
        with self.assertRaises(ValueError):
            trial.wav_peaks(path)

    def test_levels_in_words(self):
        self.assertEqual(trial.decibels(0), 'silent')
        self.assertEqual(trial.decibels(0.5), '-6.0 dB')


class Exchange(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix=RATES_IN_A_NAME)
        self.addCleanup(self.directory.cleanup)
        self.base = pathlib.Path(self.directory.name)
        self.reaper = executable(self.base / 'REAPER', FAKE_REAPER)

    def test_commands_answers_and_quit(self):
        session = trial.Session(str(self.reaper), self.base)
        self.assertEqual(session.call('track', '/a path/with\ttab.wav', 2), ['0', '20.000000'])
        self.assertEqual(session.values('info')['device_rate'], '48000')
        with self.assertRaisesRegex(trial.RefusedError, 'no command named nonsense'):
            session.call('nonsense')
        self.assertTrue(session.close())
        script = (self.base / 'serve.lua').read_text(encoding='utf-8')
        self.assertTrue(script.startswith('-- SPDX-License-Identifier: GPL-2.0-or-later\nlocal CONFIG = {'))
        self.assertTrue(script.rstrip().endswith('reaper.defer(serve)'))

    def test_a_reaper_that_exits_is_reported(self):
        exits = mock.patch.dict(os.environ, {'FAKE_REAPER': 'exit'})
        with exits, self.assertRaisesRegex(trial.StoppedError, 'REAPER exited \\(status 3\\)'):
            trial.Session(str(self.reaper), self.base)

    def test_a_start_that_is_interrupted_leaves_no_reaper(self):
        interrupted = mock.patch.object(trial.Session, 'wait', side_effect=KeyboardInterrupt)
        with interrupted, mock.patch.dict(os.environ, {'FAKE_REAPER': 'slow'}), self.assertRaises(KeyboardInterrupt):
            trial.Session(str(self.reaper), self.base)
        listing = subprocess.run(['ps', '-eo', 'args'], capture_output=True, text=True, check=False).stdout
        self.assertFalse([line for line in listing.splitlines() if str(self.reaper) in line], listing)

    def test_an_answer_written_as_reaper_leaves_is_still_read(self):
        # REAPER answers "quit" and exits. On a busy machine both can happen
        # between the look for the answer and the look at the program, and
        # that was taken for a REAPER that left without answering.
        session = trial.Session(str(self.reaper), self.base)
        self.addCleanup(session.close, ask=False)

        def gone_just_now():
            session.answer.write_text('7\tok\tsaid before leaving\n', encoding='utf-8')
            return 0

        with mock.patch.object(session.process, 'poll', gone_just_now):
            self.assertEqual(session.wait(7, 5), ['said before leaving'])
            session.answer.write_text('7\terror\tno\n', encoding='utf-8')
            with self.assertRaisesRegex(trial.RefusedError, 'no'):
                session.wait(7, 5)
        left = (
            mock.patch.object(session.process, 'poll', lambda: 3),
            mock.patch.object(session.process, 'returncode', 3),
            self.assertRaisesRegex(trial.StoppedError, r'REAPER exited \(status 3\) before answering'),
        )
        with left[0], left[1], left[2]:
            session.wait(8, 5)

    def test_no_answer_is_not_a_refusal(self):
        session = trial.Session(str(self.reaper), self.base)
        self.addCleanup(session.close, ask=False)
        with self.assertRaisesRegex(trial.StoppedError, 'no answer within 0.2 s'):
            session.wait(99, 0.2)

    def test_reaper_gets_settings_of_its_own_that_name_only_the_installed_plug_in(self):
        bundle = self.base / 'installed' / 'Convolver.vst3'
        bundle.mkdir(parents=True)
        (self.base / 'installed' / 'Other.vst3').mkdir()
        with mock.patch.object(trial, 'BUNDLES', (self.base / 'none' / 'Convolver.vst3', bundle)):
            ini, found = trial.private_profile(self.base / 'out')
        self.assertEqual(found, bundle)
        scanned = self.base / 'out' / 'reaper-profile' / 'vst3'
        self.assertEqual([path.name for path in scanned.iterdir()], ['Convolver.vst3'])
        self.assertEqual((scanned / 'Convolver.vst3').resolve(), bundle.resolve())
        text = ini.read_text(encoding='utf-8')
        for key in ('vstpath', 'vstpath64', 'vstpath_arm64'):
            self.assertIn(f'\n{key}={scanned}\n', text)
        self.assertIn('\nverchk=0\n', text)
        self.assertIn('\nvstfullstate=41797\n', text)
        # Windows: REAPER is told that its own VST3 folders are in the path
        # already. Where no symbolic link may be made a junction is, and
        # where neither can be, REAPER is shown the installed folder itself.
        refused = mock.patch.object(pathlib.Path, 'symlink_to', side_effect=OSError('not allowed'))
        asked = []

        def junction(words, **_):
            asked.append(list(map(str, words)))
            pathlib.Path(words[-2]).mkdir()
            return 0, 'Junction created'

        installed = mock.patch.object(trial, 'BUNDLES', (bundle,))
        on_windows = (mock.patch.object(trial, 'WINDOWS', new=True), mock.patch.object(trial, 'VST_SETTINGS', 58181))
        with installed, on_windows[0], on_windows[1], refused, mock.patch.object(trial, 'run', junction):
            made, shown = trial.private_profile(self.base / 'junction')
        linked = self.base / 'junction' / 'reaper-profile' / 'vst3'
        self.assertEqual(asked, [['cmd', '/c', 'mklink', '/J', str(linked / 'Convolver.vst3'), str(bundle)]])
        settings = made.read_text(encoding='utf-8')
        self.assertIn(f'\nvstpath64={linked}\n', settings)
        self.assertIn('\nvstfullstate=58181\n', settings)
        self.assertEqual(shown, bundle)
        with installed, on_windows[0], on_windows[1], refused, mock.patch.object(trial, 'run', return_value=(1, 'no')):
            made, shown = trial.private_profile(self.base / 'neither')
        self.assertIn(f'\nvstpath64={bundle.parent}\n', made.read_text(encoding='utf-8'))
        self.assertEqual(shown, bundle)
        with installed, refused, self.assertRaisesRegex(OSError, 'no link to .* could be made at .*: not allowed'):
            trial.private_profile(self.base / 'elsewhere')
        _, _ = trial.private_profile(self.base / 'more', ('linux_audio_mode=2',))
        more = (self.base / 'more' / 'reaper-profile' / 'reaper.ini').read_text(encoding='utf-8')
        self.assertTrue(more.startswith('[REAPER]\n'))
        # REAPER's folder for recordings is in the profile, so that it makes none in Documents.
        media = self.base / 'more' / 'reaper-profile' / 'media'
        self.assertTrue(media.is_dir())
        self.assertTrue(more.endswith(f'\nverchk=0\ndefault_media_path={media}\nlinux_audio_mode=2\n'))
        self.assertNotIn('coreaudio', more)
        # On a Mac the settings name the sound devices, so that REAPER does not ask which to use.
        with mock.patch.object(trial.sys, 'platform', 'darwin'):
            mac, _ = trial.private_profile(self.base / 'mac')
        lines = mac.read_text(encoding='utf-8').splitlines()
        for line in (
            'coreaudiobs=512',
            'coreaudioindevnew=<none>',
            'coreaudiooutdevnew=<default system output>',
            'coreaudiosrate=48000',
            'coreaudiosrateuse=1',
        ):
            self.assertIn(line, lines)
        session = trial.Session(str(self.reaper), self.base / 'out', profile=ini)
        self.assertTrue(session.close())
        cache = (ini.parent / 'reaper-vstplugins64.ini').read_text(encoding='utf-8')
        self.assertIn('Convolver.vst3=', cache)
        self.assertNotIn('Other', cache)


class Run(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix=RATES_IN_A_NAME)
        self.addCleanup(self.directory.cleanup)
        base = pathlib.Path(self.directory.name)
        self.base = base
        self.package = make_package(base / 'Convolver-0.0.0-macos-arm64')
        self.reaper = executable(base / 'REAPER', FAKE_REAPER)
        self.log = base / 'Convolver.log'
        self.log.write_text('before the run\n', encoding='utf-8')
        (base / 'installed' / 'Convolver.vst3').mkdir(parents=True)
        patches = [
            mock.patch.object(trial.reaper_check, 'reaper_running', lambda: False),
            mock.patch.object(trial, 'SCREENCAPTURE', str(executable(base / 'screencapture', FAKE_SCREENCAPTURE))),
            mock.patch.object(trial, 'SIPS', str(executable(base / 'sips', FAKE_SIPS))),
            mock.patch.object(trial, 'INSTALLED_EXAMPLES', base / 'none'),
            mock.patch.object(trial, 'BUNDLES', (base / 'installed' / 'Convolver.vst3',)),
            mock.patch.object(trial.time, 'sleep', lambda seconds: None),
            mock.patch.object(trial.OwnHost, 'still', 0.05),
            mock.patch.object(trial.Window, 'gave_up', ''),
            mock.patch.object(trial.Path, 'home', lambda: base),
            mock.patch.dict(os.environ, {'CONVOLVER_LOG': str(self.log), 'FAKE_COUNTER': str(base / 'counter')}),
        ]
        for patch in patches:
            patch.start()
            self.addCleanup(patch.stop)

    def run_trial(self, *extra):
        folder = self.base / 'out'
        with mock.patch('sys.stdout'):
            status = trial.main(['--package', str(self.package), '--folder', str(folder), *extra])
        results = {}
        if (folder / 'trial-results.tsv').exists():
            for line in (folder / 'trial-results.tsv').read_text(encoding='utf-8').splitlines():
                key, result, detail = line.split('\t')
                results[key] = (result, detail)
        return status, results

    def test_the_reaper_part_alone(self):
        status, results = self.run_trial('--reaper', str(self.reaper))
        self.assertEqual(status, 0)
        self.assertEqual([key for key in results if key.endswith('.stopped')], [])
        failed = {key: detail for key, (result, detail) in results.items() if result == 'fail'}
        self.assertEqual(failed, {})
        for key in ('rates.48000', 'rates.96000-silent', 'rates.repeat-96000', 'rates.reopened-48000', 'six.render'):
            self.assertEqual(results[key][0], 'pass', key)
        self.assertEqual(results['window'][0], 'skip')
        self.assertEqual(results['host'][0], 'skip')
        self.assertIn('REAPER added no Undo step', results['undo.script-gain'][1])
        self.assertEqual((self.base / 'out' / 'convolver-log.txt').read_text(encoding='utf-8'), '')

    def mac_tools(self):
        return (
            '--window-tool',
            str(executable(self.base / 'window_tool', FAKE_WINDOW_TOOL)),
            '--host-tool',
            str(executable(self.base / 'trial_host', FAKE_HOST)),
        )

    def commands(self):
        """What the stand-in host was sent, in order."""
        return pathlib.Path(os.environ['FAKE_COUNTER'] + '.commands').read_text(encoding='utf-8').split()

    def test_the_whole_run_with_the_mac_tools(self):
        before = sorted(path.name for path in self.base.iterdir())
        status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools())
        self.assertEqual(status, 0)
        failed = {key: detail for key, (result, detail) in results.items() if result == 'fail'}
        self.assertEqual(failed, {})
        for key in (
            'window.found',
            'window.picture.opened',
            'window.picture.wrong-rate',
            'window.closed',
            'host.window-opened',
            'host.picture.opened',
            'host.tree.opened',
            'host.show.Details',
            'host.drop.loaded',
            'host.keys.return-sets',
            'host.keys.escape-restores',
            'host.wrong-rate',
            'host.list.48000',
            'host.list.named',
            'host.list.96000',
            'host.list.48000-again',
            'host.size.large',
            'remote.window-opened',
            'remote.picture.opened',
            'reaper.quit',
            'reaper.profile',
        ):
            self.assertEqual(results[key][0], 'pass', (key, results[key][1]))
        self.assertIn('Status: Mismatch', results['host.list.44100'][1])
        for name in ('window-opened.png', 'host-opened.png', 'host-list-48000.png', 'remote-opened.png'):
            self.assertTrue((self.base / 'out' / 'pictures' / name).exists(), name)
        self.assertIn(
            'echo-48k-repeat-96k.txt', (self.base / 'out' / 'trees' / 'host-list-48000.txt').read_text(encoding='utf-8')
        )
        # Nothing was written beside the trial's folder but what the stand-ins keep.
        new = sorted(path.name for path in self.base.iterdir() if path.name not in before)
        self.assertEqual(
            [name for name in new if not name.startswith(('counter', 'window_tool', 'trial_host'))], ['out']
        )
        # Each host was asked to quit, and none is left.
        self.assertEqual(self.commands().count('quit'), 2)
        self.assertFalse(self.runs('trial_host'))

    def test_no_picture_is_taken_while_reaper_shows_an_alert(self):
        with mock.patch.dict(os.environ, {'FAKE_LEVEL': '8'}):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools()[:2])
        self.assertEqual(status, 0)
        self.assertEqual(results['window.picture.opened'][0], 'fail')
        self.assertIn('not taken: the host has another window open', results['window.picture.opened'][1])
        self.assertFalse((self.base / 'out' / 'pictures').exists())

    def test_no_picture_is_taken_while_reaper_has_a_dialog_open(self):
        with mock.patch.dict(os.environ, {'FAKE_REAPER_DIALOG': '1'}):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools()[:2])
        self.assertEqual(status, 0)
        for key in ('window.picture.opened', 'window.picture.wrong-rate'):
            self.assertEqual(results[key][0], 'fail')
            self.assertIn("'Open'", results[key][1])
        self.assertFalse((self.base / 'out' / 'pictures').exists())

    def test_without_the_permission_for_pictures_they_are_left_out(self):
        with mock.patch.dict(os.environ, {'FAKE_SCREEN': 'no'}):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['window.permissions'], ('info', 'screen=no'))
        for key in ('window.picture.opened', 'window.picture.wrong-rate', 'remote.picture.opened'):
            self.assertEqual(results[key][0], 'skip')
            self.assertIn('Screen & System Audio Recording', results[key][1])
        # The host draws its own window, which needs no permission.
        self.assertEqual(results['host.picture.opened'][0], 'pass')
        taken = sorted(path.name for path in (self.base / 'out' / 'pictures').iterdir())
        self.assertEqual([name for name in taken if not name.startswith('host-')], [])
        self.assertEqual(results['window.closed'][0], 'pass')
        self.assertEqual(results['remote.window-opened'][0], 'pass')

    def test_a_wrong_rate_passes_only_when_the_window_says_mismatch(self):
        status, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['host.wrong-rate'][0], 'pass')
        self.assertIn('Status: Mismatch', results['host.wrong-rate'][1])
        # A host that plays nothing has given Convolver no rate to compare:
        # nothing was shown either way, which is no pass.
        shutil.rmtree(self.base / 'out')
        with mock.patch.dict(os.environ, {'FAKE_STATUS_AT_WRONG_RATE': 'Waiting for host'}):
            _, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(results['host.wrong-rate'][0], 'skip')
        self.assertIn('Status: Waiting for host', results['host.wrong-rate'][1])
        # A Status that is empty, or says anything else, is a failure.
        for said in ('', 'Active', 'No filter'):
            shutil.rmtree(self.base / 'out')
            with mock.patch.dict(os.environ, {'FAKE_STATUS_AT_WRONG_RATE': said}):
                _, results = self.run_trial('--skip-reaper', *self.mac_tools())
            self.assertEqual(results['host.wrong-rate'][0], 'fail', said)

    def test_a_status_that_cannot_be_read_at_a_wrong_rate_fails(self):
        with mock.patch.dict(os.environ, {'FAKE_HOST_REFUSES_STATUS_AT': '48000'}):
            _, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(results['host.wrong-rate'][0], 'fail')
        self.assertIn('Status: (not read: ', results['host.wrong-rate'][1])

    def test_the_sound_devices_sample_rate_is_put_back(self):
        rate = pathlib.Path(os.environ['FAKE_COUNTER'] + '.rate')
        with mock.patch.dict(os.environ, {'FAKE_REAPER_SETS_RATE': '1'}):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools()[:2])
        self.assertEqual(status, 0)
        self.assertEqual(results['sound.before'], ('info', 'output "Speakers" at 44100 Hz'))
        self.assertEqual(results['sound.restored'][0], 'info')
        self.assertIn('"Speakers" to 44100 Hz (device 73: was 48000 Hz, now 44100 Hz', results['sound.restored'][1])
        self.assertEqual(rate.read_text(encoding='utf-8'), '44100')

    def test_a_sound_device_left_alone_is_not_set(self):
        status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools()[:2])
        self.assertEqual(status, 0)
        self.assertEqual(results['sound.restored'], ('info', 'no rate had changed'))
        self.assertFalse(pathlib.Path(os.environ['FAKE_COUNTER'] + '.rate').exists())
        self.assertNotIn('sound.no-48000', results)

    def test_an_output_that_does_not_offer_48_khz_is_said(self):
        with mock.patch.dict(os.environ, {'FAKE_RATES': '44100,88200'}):
            _, results = self.run_trial('--skip-reaper', *self.mac_tools()[:2])
        self.assertEqual(results['sound.no-48000'][0], 'info')
        self.assertIn('"Speakers" offers 44100, 88200 Hz, not 48000', results['sound.no-48000'][1])

    def test_a_range_of_rates_offers_what_lies_in_it(self):
        # Core Audio gives a range as well as single rates, and window_tool
        # writes it "low-high": 48 kHz lies in one and not in the other.
        with mock.patch.dict(os.environ, {'FAKE_RATES': '44100-96000'}):
            _, results = self.run_trial('--skip-reaper', *self.mac_tools()[:2])
        self.assertNotIn('sound.no-48000', results)
        shutil.rmtree(self.base / 'out')
        with mock.patch.dict(os.environ, {'FAKE_RATES': '8000-44100,88200-96000,nonsense'}):
            _, results = self.run_trial('--skip-reaper', *self.mac_tools()[:2])
        self.assertIn('"Speakers" offers 8000-44100, 88200-96000, nonsense Hz, not 48000', results['sound.no-48000'][1])

    def test_one_device_for_output_and_input_keeps_its_output_row(self):
        # The default output and input can be one device: its input row must
        # not take the place of its output row, which the warning reads.
        rate = pathlib.Path(os.environ['FAKE_COUNTER'] + '.rate')
        changes = {'FAKE_RATES': '44100', 'FAKE_INPUT': 'same', 'FAKE_REAPER_SETS_RATE': '1'}
        with mock.patch.dict(os.environ, changes):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools()[:2])
        self.assertEqual(status, 0)
        self.assertEqual(
            results['sound.before'], ('info', 'output "Speakers" at 44100 Hz; input "Speakers" at 44100 Hz')
        )
        self.assertIn('"Speakers" offers 44100 Hz, not 48000', results['sound.no-48000'][1])
        # Put back once, though two rows name the device.
        self.assertEqual(rate.read_text(encoding='utf-8'), '44100')
        self.assertEqual(pathlib.Path(f'{rate}.set').read_text(encoding='utf-8'), '73\n')
        self.assertEqual(results['sound.restored'][1].count('"Speakers" to 44100 Hz'), 1)

    def test_the_host_part_alone(self):
        folder = self.base / 'host-only'
        with mock.patch('sys.stdout'):
            status = trial.main(
                [
                    '--skip-reaper',
                    '--folder',
                    str(folder),
                    '--host-filter',
                    str(self.package / trial.ECHO_44 / 'filter.cfg'),
                    *self.mac_tools(),
                ]
            )
        self.assertEqual(status, 0)
        text = (folder / 'trial-results.tsv').read_text(encoding='utf-8')
        self.assertIn('reaper\tskip', text)
        self.assertIn('host.drop.loaded\tpass', text)
        self.assertIn('host.keys.return-sets\tpass', text)
        # Without a package there are no examples to make a list of.
        self.assertNotIn('host.list', text)
        self.assertNotIn('\tfail\t', text)

    def stopped_run(self, **environment):
        wait = trial.Session.wait
        quick = mock.patch.object(
            trial.Session, 'wait', lambda session, number, timeout: wait(session, number, min(timeout, 1.5))
        )
        with quick, mock.patch.dict(os.environ, environment):
            return self.run_trial('--reaper', str(self.reaper), *self.mac_tools())

    def forget(self):
        """Clears what one run left, for another in the same test."""
        shutil.rmtree(self.base / 'out')
        for path in self.base.glob('counter*'):
            path.unlink()

    def test_a_reaper_that_stops_answering_is_stopped_and_asked_nothing_more(self):
        for environment, said in (
            ({'FAKE_REAPER_HANGS': 'enable'}, 'no answer within 1.5 s'),
            ({'FAKE_REAPER_DIES': 'enable'}, 'REAPER exited (status 9)'),
        ):
            with self.subTest(environment):
                status, results = self.stopped_run(**environment)
                self.assertEqual(status, 0)
                self.assertEqual(results['reaper.stopped'][0], 'fail')
                self.assertIn(
                    'was stopped in the part "rates" without being asked to save', results['reaper.stopped'][1]
                )
                # No command was written after the one that got no answer, not even to save or quit.
                self.assertFalse((self.base / 'out' / 'serve-command.txt').exists())
                self.assertFalse((self.base / 'out' / 'serve-at-quit.rpp').exists())
                self.assertIn(said, results['reaper.stopped'][1])
                # What it had found is kept; nothing after the part that stopped was tried in REAPER.
                self.assertEqual(results['rates.48000'][0], 'pass')
                later = [key for key in results if key.split('.')[0] in ('six', 'undo', 'window', 'play')]
                self.assertEqual(later, [])
                self.assertNotIn('reaper.quit', results)
                # The stand-in was stopped, and the part that needs no REAPER still ran.
                self.assertFalse(self.runs('REAPER'))
                self.assertEqual(results['host.keys.return-sets'][0], 'pass')
                self.forget()

    def runs(self, name):
        """Whether a stand-in this test started (REAPER, trial_host) is still running."""
        listing = subprocess.run(['ps', '-eo', 'args'], capture_output=True, text=True, check=False).stdout
        return any(str(self.base / name) in line for line in listing.splitlines())

    def test_a_host_that_stops_answering_is_stopped_and_sent_nothing_more(self):
        with mock.patch.object(trial.OwnHost, 'patience', 1.5), mock.patch.dict(
            os.environ, {'FAKE_HOST_HANGS': 'focus'}
        ):
            status, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['host.stopped'][0], 'fail')
        self.assertIn('the host gave no answer to "focus" within 1.5 s', results['host.stopped'][1])
        self.assertIn('the rest of this part was not run', results['host.stopped'][1])
        # What it had found is kept, and it was sent nothing after the command that got no
        # answer, not even to quit: the one command after it went to the next part's host.
        self.assertEqual(results['host.drop.loaded'][0], 'pass')
        self.assertNotIn('host.keys.type-12', results)
        sent = self.commands()
        self.assertEqual(sent[sent.index('focus') + 1 :], ['quit'])
        self.assertEqual(sent.count('quit'), 1)
        self.assertEqual(results['remote.window-opened'][0], 'pass')
        self.assertFalse(self.runs('trial_host'))

    def test_a_host_that_does_not_come_up_fails_its_parts_only(self):
        with mock.patch.dict(os.environ, {'FAKE_HOST': 'exit'}):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools())
        self.assertEqual(status, 0)
        for key in ('host.window-opened', 'remote.window-opened'):
            self.assertEqual(results[key][0], 'fail')
            self.assertIn('cannot instantiate the unit', results[key][1])
        self.assertNotIn('host.picture.opened', results)
        self.assertEqual(results['reaper.quit'][0], 'pass')

    def test_a_step_the_host_refuses_does_not_end_the_part(self):
        with mock.patch.dict(os.environ, {'FAKE_HOST_REFUSES': 'drop'}):
            status, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['host.drop.filter'][0], 'fail')
        self.assertIn('drop: the window shows no control labelled', results['host.drop.filter'][1])
        self.assertNotIn('host.drop.loaded', results)
        self.assertNotIn('host.stopped', results)
        self.assertEqual(results['host.keys.return-sets'][0], 'pass')
        self.assertEqual(results['host.size.large'][0], 'pass')

    def test_a_window_out_of_sight_is_not_read_and_the_rest_is_skipped(self):
        # Convolver does not refresh a window nobody can see: what it shows is old.
        with mock.patch.object(trial.OwnHost, 'out_of_sight', 0.2), mock.patch.dict(
            os.environ, {'FAKE_OUT_OF_SIGHT_AFTER': 'drop'}
        ):
            status, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['host.out-of-sight'][0], 'skip')
        self.assertIn('not in sight', results['host.out-of-sight'][1])
        self.assertEqual(results['host.drop.filter'][0], 'pass')
        self.assertNotIn('host.drop.loaded', results)
        self.assertNotIn('host.keys.return-sets', results)
        self.assertEqual([key for key, (result, _) in results.items() if result == 'fail'], [])
        # The host still answers, so it is asked to quit, and the next part runs.
        self.assertEqual(self.commands().count('quit'), 2)
        self.assertEqual(results['remote.window-opened'][0], 'pass')
        self.assertFalse(self.runs('trial_host'))

    def test_keys_that_the_window_does_not_act_on_go_straight_to_the_box(self):
        with mock.patch.dict(os.environ, {'FAKE_KEYS_NEED': 'responder'}):
            status, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['host.keys.by-window.return-sets'][0], 'info')
        self.assertIn('NOT as expected', results['host.keys.by-window.return-sets'][1])
        for key in ('host.keys.return-sets', 'host.keys.escape-restores'):
            self.assertEqual(results[key][0], 'pass')
            self.assertIn('keys straight to the box', results[key][1])
        self.assertIn("after -9 and Return the box holds '-9'", results['host.keys.return-sets'][1])
        self.assertEqual([key for key, (result, _) in results.items() if result == 'fail'], [])
        sent = self.commands()
        self.assertEqual(sent.count('keys'), 2)
        # Keys that neither way delivers are a failure of the second way only.
        self.forget()
        with mock.patch.dict(os.environ, {'FAKE_KEYS_NEED': 'neither'}):
            status, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(results['host.keys.return-sets'][0], 'fail')
        self.assertEqual(results['host.keys.by-window.return-sets'][0], 'info')

    def test_keys_the_window_acts_on_are_sent_one_way_only(self):
        status, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['host.keys.return-sets'][0], 'pass')
        self.assertIn("after -12 and Return the box holds '-12'", results['host.keys.return-sets'][1])
        self.assertNotIn('host.keys.by-window.return-sets', results)
        self.assertEqual(self.commands().count('keys'), 1)
        self.assertEqual(results['host.keys.sight'][0], 'info')

    def test_a_picture_that_is_not_taken_is_the_last_one_tried(self):
        # Where macOS asks whether pictures may go on, the first waits for the answer; no more do.
        executable(self.base / 'screencapture', '#!/bin/sh\necho asked >>"$FAKE_COUNTER.asked"\nexit 1\n')
        status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['window.picture.opened'][0], 'fail')
        for key in ('window.picture.wrong-rate', 'remote.picture.opened'):
            self.assertEqual(results[key][0], 'skip')
            self.assertIn('window-opened.png was tried and not taken', results[key][1])
        asked = pathlib.Path(os.environ['FAKE_COUNTER'] + '.asked').read_text(encoding='utf-8')
        self.assertEqual(asked.count('asked'), 1)
        # The host's own pictures of its own window need nothing and are still drawn.
        self.assertEqual(results['host.picture.opened'][0], 'pass')

    def test_an_interrupted_run_stops_its_host_and_puts_the_lists_back(self):
        recent = self.base / 'recent-filters.txt'
        recent.write_text('/music/mine.cfg\n', encoding='utf-8')
        environment = {
            **os.environ,
            'HOME': str(self.base),
            'FAKE_PAUSE_AT': 'echo-44100',
            'FAKE_RECENT': str(recent),
        }
        process = subprocess.Popen(
            [
                sys.executable,
                str(ROOT / 'scripts' / 'smoke' / 'trial.py'),
                '--skip-reaper',
                '--package',
                str(self.package),
                '--folder',
                str(self.base / 'out'),
                *self.mac_tools(),
            ],
            env=environment,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        paused = pathlib.Path(os.environ['FAKE_COUNTER'] + '.paused')
        end = time.monotonic() + 90
        while not paused.exists() and process.poll() is None and time.monotonic() < end:
            time.sleep(0.05)
        self.assertTrue(paused.exists(), 'the trial did not reach the filter dropped on the window')
        self.assertEqual(len(recent.read_text(encoding='utf-8').splitlines()), 2)
        process.send_signal(signal.SIGTERM)
        output, _ = process.communicate(timeout=60)
        self.assertEqual(process.returncode, 130, output)
        self.assertIn('trial: interrupted (signal 15)', output)
        self.assertEqual(recent.read_text(encoding='utf-8'), '/music/mine.cfg\n')
        self.assertFalse(self.runs('trial_host'))

    def test_a_reaper_that_does_not_start_the_script_leaves_the_host_part(self):
        status, results = self.stopped_run(FAKE_REAPER='exit')
        self.assertEqual(status, 0)
        self.assertEqual(results['reaper.started'][0], 'fail')
        self.assertIn('REAPER wrote no start-up messages', results['reaper.started'][1])
        self.assertNotIn('rates.48000', results)
        self.assertEqual(results['host.keys.return-sets'][0], 'pass')

    def test_an_interrupt_while_a_failed_start_is_recorded_leaves_no_reaper(self):
        wait = trial.Session.wait
        quick = mock.patch.object(
            trial.Session, 'wait', lambda session, number, timeout: wait(session, number, min(timeout, 1.5))
        )
        interrupted = mock.patch.object(trial.Trial, 'not_started', side_effect=KeyboardInterrupt('Control-C'))
        with quick, interrupted, mock.patch.dict(os.environ, {'FAKE_REAPER': 'slow'}):
            status, _ = self.run_trial('--reaper', str(self.reaper))
        self.assertEqual(status, 130)
        self.assertFalse(self.runs('REAPER'))

    def test_no_key_or_press_goes_to_another_program(self):
        # The window tool has no command that reads or works another program's window, and the
        # trial sends it none: a stand-in that refuses all but its four shows every call made.
        status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertFalse([detail for _, detail in results.values() if 'no command named' in detail])
        tool = (ROOT / 'scripts' / 'smoke' / 'window_tool.swift').read_text(encoding='utf-8')
        cases = re.findall(r'^case "([a-z-]+)":', tool, re.MULTILINE)
        self.assertEqual(cases, ['permissions', 'windows', 'sound', 'sound-rate'])
        # Nothing the trial runs reads or works another program's window, asks macOS for a
        # permission, takes the keys from the program in front or opens a file dialog.
        words = (
            'AXUIElement',
            'AXIsProcessTrusted',
            'AXObserver',
            'CGEvent',
            'CGRequestScreenCaptureAccess',
            'CGWindowListCreateImage',
            'SCShareableContent',
            'NSAppleScript',
            'osascript',
            'NSOpenPanel',
            'NSSavePanel',
            'AVCapture',
            'tccutil',
            'activateIgnoringOtherApps',
            ' activate]',
            'makeKeyAndOrderFront',
        )
        for name in (
            'smoke/window_tool.swift',
            'smoke/trial_host.m',
            'smoke/trial.py',
            'smoke/reaper_part.py',
            'smoke_trial.sh',
            'reaper/serve.lua',
        ):
            text = (ROOT / 'scripts' / name).read_text(encoding='utf-8')
            for word in words:
                self.assertNotIn(word, text, name)

    def test_convolvers_own_lists_are_put_back(self):
        recent = self.base / 'recent-filters.txt'  # Beside the log that CONVOLVER_LOG names.
        recent.write_text('/music/mine.cfg\n', encoding='utf-8')
        view = self.base / 'response-view.txt'
        original = trial.OwnHost.views

        def views(host):
            view.write_text('view=decay\n', encoding='utf-8')  # As the window does when a view is chosen.
            return original(host)

        with mock.patch.object(trial.OwnHost, 'views', views), mock.patch.dict(
            os.environ, {'FAKE_RECENT': str(recent)}
        ):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['host.list.48000'][0], 'pass')
        self.assertEqual(recent.read_text(encoding='utf-8'), '/music/mine.cfg\n')
        self.assertFalse(view.exists())
        self.assertEqual(results['settings.restored'][0], 'info')
        for name in ('recent-filters.txt', 'response-view.txt'):
            self.assertIn(name, results['settings.restored'][1])
        self.assertEqual([path.name for path in self.base.glob('*trial-restore*')], [])

    def test_a_fault_in_one_part_does_not_lose_the_parts_after_it(self):
        def faulty(_trial):
            raise IndexError('an answer without a value')

        with mock.patch.object(trial.Trial, 'six_outputs', faulty):
            status, results = self.run_trial('--reaper', str(self.reaper))
        self.assertEqual(status, 0)
        self.assertEqual(results['six.stopped'], ('fail', 'IndexError: an answer without a value'))
        self.assertEqual(results['play.echo'][0], 'pass')
        self.assertEqual(results['reaper.quit'][0], 'pass')
        self.assertIn('log.no-audio-fault', results)

    def test_a_reaper_that_lists_another_plug_in_fails_the_profile_check(self):
        with mock.patch.dict(os.environ, {'FAKE_REAPER_SCANS': 'more'}):
            status, results = self.run_trial('--reaper', str(self.reaper))
        self.assertEqual(status, 0)
        self.assertEqual(results['reaper.profile'][0], 'fail')
        self.assertIn('1 other VST plug-in(s) that are not its own', results['reaper.profile'][1])

    def test_without_an_installed_plug_in_reaper_is_not_started(self):
        with mock.patch.object(trial, 'BUNDLES', (self.base / 'none' / 'Convolver.vst3',)):
            status, results = self.run_trial('--reaper', str(self.reaper))
        self.assertEqual(status, 0)
        self.assertEqual(results['reaper'][0], 'fail')
        self.assertNotIn('rates.48000', results)

    def test_nothing_starts_without_a_package_reaper_or_a_new_folder(self):
        with mock.patch('sys.stdout'):
            self.assertEqual(trial.main(['--package', str(self.base), '--folder', str(self.base / 'out')]), 2)
            self.assertEqual(
                trial.main(
                    ['--package', str(self.package), '--folder', str(self.base / 'out'), '--reaper', '/no/reaper']
                ),
                2,
            )
            arguments = ['--package', str(self.package), '--folder', str(self.package), '--reaper', str(self.reaper)]
            self.assertEqual(trial.main(arguments), 2)
            # An empty folder that exists is not the trial's either.
            (self.base / 'empty').mkdir()
            arguments[3] = str(self.base / 'empty')
            self.assertEqual(trial.main(arguments), 2)
            self.assertEqual(list((self.base / 'empty').iterdir()), [])
            with mock.patch.object(trial.reaper_check, 'reaper_running', lambda: True):
                arguments[3] = str(self.base / 'out')
                self.assertEqual(trial.main(arguments), 2)
        self.assertFalse((self.base / 'out').exists())


# A stand-in REAPER for reaper_part.py: it keeps the plug-in's settings, the
# loaded preset included, through "save" and "open", renders a level that
# follows them (6000 at -3 dB, 7000 for the estimate, 5000 for two filters
# to compare, 8000 for the clip alone), and writes the lines the plug-in
# would to the Convolver log, under its own process number. FAKE_PART_VERSION
# and FAKE_PART_BUILD are what the plug-in calls itself, FAKE_PART_OS what
# REAPER runs as; FAKE_PART_GAIN_STUCK ignores a new Gain, FAKE_PART_DEAF_SWITCH
# REAPER's own bypass of the effect, FAKE_PART_PAIR_LOST reopens a project of
# two filters with the first alone (which sounds the same), FAKE_PART_DEAF_BYPASS
# a Bypass, FAKE_PART_NO_AU has no Audio Unit by name, FAKE_PART_AU_STATE is
# what a track's saved state holds in place of the Audio Unit's property
# list, FAKE_PART_AU_DEAF takes a saved state and loads nothing from it, and
# FAKE_REAPER_HANGS names a command it gives no answer to.
FAKE_PART_REAPER = textwrap.dedent(
    r"""
    #!/usr/bin/env python3
    import atexit, base64, json, os, plistlib, re, struct, subprocess, sys, time
    text = open(sys.argv[-1], encoding='utf-8').read()
    config = dict(re.findall(r'^  (\w+) = "(.*)",$', text, re.MULTILINE))
    ini = sys.argv[sys.argv.index('-cfgfile') + 1]
    scanned = re.search(r'^vstpath64=(.*)$', open(ini, encoding='utf-8').read(), re.MULTILINE).group(1)
    version = os.environ.get('FAKE_PART_VERSION', '1.3.0')
    build = os.environ.get('FAKE_PART_BUILD', '64-bit Arm')
    instances = 0
    # The window on Linux: a program in the bundle, which the plug-in starts
    # (FAKE_PART_WINDOW names another, or "none") and which ends with the
    # window unless FAKE_PART_WINDOW_STAYS.
    windows = []

    def close_windows():
        for window in windows:
            window.kill()
            window.wait()
        del windows[:]

    atexit.register(close_windows)

    def answer(number, state, *values):
        with open(config['answer'] + '.partial', 'w', encoding='utf-8') as file:
            file.write('\t'.join([str(number), state, *values]) + '\n')
        os.replace(config['answer'] + '.partial', config['answer'])

    def log(kind, message):
        with open(os.environ['CONVOLVER_LOG'], 'a', encoding='utf-8') as file:
            file.write(f'2026-12-29 01:00:00 Convolver {version} {kind} #{instances} in REAPER '
                       f'(process {os.getpid()}): {message}\n')

    def wav(path, level):
        data = struct.pack('<hh', level, level)
        header = struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(data), b'WAVE', b'fmt ', 16, 1, 2, 48000,
                             192000, 4, 16, b'data', len(data))
        open(path, 'wb').write(header + data)

    new = {'kind': '', 'preset': '', 'gain': 0.0, 'mode': 0, 'bypass': False, 'enabled': True}
    state = dict(new)

    def loaded():
        pair = '; Comparison: Slot A (filter.cfg) plays, compared with slot B (filter.cfg); Match levels on'
        log(state['kind'], 'Request 1: Loaded a filter for 48000 Hz, 2 in, 2 out. Restored settings: gain 0 dB'
            + (pair if 'pair' in state['preset'] else '') + '.')
        log(state['kind'], 'Started at 48000 Hz, 2 in, 2 out, blocks of up to 512 frames.')

    def started(kind):
        global instances
        instances += 1
        state['kind'] = kind
        where = scanned + '/Convolver.vst3' if kind == 'VST3' else os.environ['FAKE_PART_AU']
        log(kind, f'Session: Convolver {version} ({build}), FFT backend stand-in, process {os.getpid()}, '
            f'host program REAPER, loaded from {where}/Contents/MacOS/Convolver.')

    answer(0, 'ok', 'ready')
    while True:
        try:
            line = open(config['command'], encoding='utf-8').read().rstrip('\n')
        except FileNotFoundError:
            time.sleep(0.01)
            continue
        os.remove(config['command'])
        number, verb, *arguments = line.split('\t')
        if verb == os.environ.get('FAKE_REAPER_HANGS'):
            time.sleep(600)
        if verb == 'info':
            answer(number, 'ok', 'reaper=7.0/fake', 'os=' + os.environ.get('FAKE_PART_OS', 'macOS-arm64'))
        elif verb == 'new':
            state = dict(new)
            answer(number, 'ok', '48000')
        elif verb == 'track':
            answer(number, 'ok', '0', '20.000000')
        elif verb == 'fx':
            kind = 'Audio Unit' if arguments[1].startswith('AU') else 'VST3'
            if kind == 'Audio Unit' and 'FAKE_PART_NO_AU' in os.environ:
                answer(number, 'error', 'REAPER has no plug-in named ' + ' or '.join(arguments[1:]))
                continue
            started(kind)
            answer(number, 'ok', arguments[1] + ' (Convolver)', kind, '9')
        elif verb == 'list_effects':
            answer(number, 'ok', 'false')
        elif verb == 'state_to':
            # An Audio Unit's state as REAPER 7.86 keeps it (seen on a Mac): twelve
            # numbers of its own, the property list's length, the list, and a
            # little more.
            held = plistlib.dumps({'data': b'none'}, fmt=plistlib.FMT_BINARY)
            if 'FAKE_PART_AU_STATE' in os.environ:
                held = os.environ['FAKE_PART_AU_STATE'].encode()
            data = struct.pack('<13I', 1001, 0, 2, 1, 0, 2, 0, 2, 1, 0, 2, 0, len(held)) + held + bytes(9)
            text = base64.b64encode(data).decode()
            lines = ['<TRACK', '  <FXCHAIN', '    <AU "AU: Convolver (Convolver)" "Convolver: Convolver" "" 1 2 3']
            lines += ['      ' + text[at:at + 40] for at in range(0, len(text), 40)]
            open(arguments[1], 'w', encoding='utf-8').write('\n'.join([*lines, '    >', '  >', '>', '']))
            answer(number, 'ok', '100')
        elif verb == 'state_from':
            lines = open(arguments[1], encoding='utf-8').read().split('\n')
            data = b''.join(base64.b64decode(line.strip()) for line in lines[3:lines.index('    >')])
            length, = struct.unpack_from('<I', data, 48)
            taken = plistlib.loads(data[52:52 + length])
            if len(data) == 52 + length + 9 and 'FAKE_PART_AU_DEAF' not in os.environ:
                state['preset'] = taken['name']
                loaded()
            answer(number, 'ok', 'true')
        elif verb == 'preset':
            state['preset'] = os.path.basename(arguments[1])
            loaded()
            answer(number, 'ok', 'true')
        elif verb == 'status':
            if state['kind'] == 'Audio Unit':
                # The Audio Unit's Status is a parameter with a word for each state.
                answer(number, 'ok', 'Active' if state['preset'] else 'No filter')
            else:
                answer(number, 'ok', 'Filter loaded: 48000 Hz, 2 in, 2 out.' if state['preset'] else 'No filter.')
        elif verb == 'parameters':
            modes = ('Manual', 'Auto (Estimated)', 'Auto (Clip-safe)')
            answer(number, 'ok', f'Gain={state["gain"]:.1f}|0.5', f'Gain mode={modes[state["mode"]]}|0.0')
        elif verb == 'set':
            name, value = arguments[1], float(arguments[2])
            if name == 'Gain':
                if 'FAKE_PART_GAIN_STUCK' not in os.environ:
                    state['gain'] = round(-100 + 124 * value, 1)
                answer(number, 'ok', f'{state["gain"]:.1f}')
            elif name == 'Gain mode':
                state['mode'] = round(value * 2)
                answer(number, 'ok', ('Manual', 'Auto (Estimated)', 'Auto (Clip-safe)')[state['mode']])
            elif name == 'Bypass' and state['kind'] == 'Audio Unit':
                # The Audio Unit has no Bypass of its own: the name finds REAPER's
                # switch for the effect, which this would then set.
                state['enabled'] = value <= 0.5
                answer(number, 'ok', 'bypassed' if value > 0.5 else 'normal')
            elif name == 'Bypass':
                state['bypass'] = value > 0.5 and 'FAKE_PART_DEAF_BYPASS' not in os.environ
                answer(number, 'ok', 'bypassed' if value > 0.5 else 'normal')
            else:
                answer(number, 'error', 'Convolver has no parameter named ' + name)
        elif verb == 'show':
            program = os.environ.get('FAKE_PART_WINDOW') or os.path.join(
                os.path.realpath(scanned + '/Convolver.vst3'), 'Contents', 'x86_64-linux', 'convolver-window-qt6')
            if arguments[1] != '1':
                if 'FAKE_PART_WINDOW_STAYS' not in os.environ:
                    close_windows()
            elif program != 'none':
                # A shell under the window program's name, which waits for a
                # line that never comes and so stays until it is stopped.
                windows.append(subprocess.Popen([program, '-c', 'read wait'], stdin=subprocess.PIPE))
            state['shown'] = arguments[1] == '1'
            answer(number, 'ok')
        elif verb == 'shown':
            answer(number, 'ok', str(state.get('shown', False)).lower(), str(state.get('shown', False)).lower())
        elif verb == 'enable':
            state['enabled'] = arguments[1] == '1' or 'FAKE_PART_DEAF_SWITCH' in os.environ
            answer(number, 'ok', str(state['enabled']).lower())
        elif verb == 'render':
            if not state['enabled'] or state['bypass'] or not state['preset']:
                level = 8000
            elif 'pair' in state['preset'] or state['preset'] == 'only-a.vstpreset':
                level = 5000
            elif state['mode'] == 1:
                level = 7000
            else:
                level = 6000 if state['gain'] == -3.0 else 8001
            wav(os.path.join(arguments[0], arguments[1] + '.wav'), level)
            answer(number, 'ok', 'yes')
        elif verb == 'save':
            json.dump(state, open(arguments[0], 'w', encoding='utf-8'))
            answer(number, 'ok', 'yes', '0')
        elif verb == 'open':
            state = json.load(open(arguments[0], encoding='utf-8'))
            if 'FAKE_PART_PAIR_LOST' in os.environ and 'pair' in state['preset']:
                state['preset'] = 'only-a.vstpreset'
            started(state['kind'])
            loaded()
            answer(number, 'ok', arguments[0], '1')
        elif verb == 'quit':
            answer(number, 'ok')
            sys.exit(0)
        else:
            answer(number, 'error', 'no command named ' + verb)
    """
).lstrip()

# A stand-in convolver for reaper_part.py: --compare says two files match
# when their last samples are the same, and --filter writes the level the
# stand-in REAPER renders for the same gain.
FAKE_PART_CLI = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import struct, sys
    if sys.argv[1] == '--compare':
        same = open(sys.argv[2], 'rb').read()[-4:] == open(sys.argv[3], 'rb').read()[-4:]
        print('Match: no sample differs.' if same else 'Different: samples differ.')
        sys.exit(0 if same else 1)
    arguments = dict(zip(sys.argv[1::2], sys.argv[2::2]))
    level = {'-3.0': 6000, 'auto': 7000}.get(arguments.get('--gain-db'), 8001)
    data = struct.pack('<hh', level, level)
    header = struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(data), b'WAVE', b'fmt ', 16, 1, 2, 48000, 192000, 4,
                         16, b'data', len(data))
    open(arguments['--output'], 'wb').write(header + data)
    """
).lstrip()

# A stand-in convolver-preset: writes its last argument; with
# FAKE_PART_NO_BANK it knows no --bank, as a release before EDGE-4.
FAKE_PART_PRESET_TOOL = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import os, sys
    if '--bank' in sys.argv and 'FAKE_PART_NO_BANK' in os.environ:
        print('convolver-preset: error: invalid option: --bank')
        sys.exit(2)
    if '--bank' in sys.argv and 'FAKE_PART_BANK_BROKEN' in os.environ:
        print('convolver-preset: error: cannot write the preset')
        sys.exit(1)
    if sys.argv[-1].endswith('.aupreset'):
        import plistlib
        plistlib.dump({'name': os.path.basename(sys.argv[-1]), 'data': b'filter'}, open(sys.argv[-1], 'wb'))
    else:
        open(sys.argv[-1], 'w').write('preset')
    """
).lstrip()


class ReaperPart(unittest.TestCase):
    """reaper_part.py against the stand-in REAPER: what each part finds, and
    what it leaves for the person."""

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix=RATES_IN_A_NAME)
        self.addCleanup(self.directory.cleanup)
        base = pathlib.Path(self.directory.name)
        self.base = base
        self.package = make_package(base / 'Convolver-1.3.0-macos-arm64')
        (self.package / reaper_part.REPEAT_48).mkdir(parents=True)
        (self.package / reaper_part.REPEAT_48 / 'filter.cfg').write_bytes(b'x')
        executable(self.package / reaper_part.CLI, FAKE_PART_CLI)
        executable(self.package / reaper_part.PRESET_TOOL, FAKE_PART_PRESET_TOOL)
        self.reaper = executable(base / 'REAPER', FAKE_PART_REAPER)
        self.log = base / 'Convolver.log'
        self.log.write_text('before the run\n', encoding='utf-8')
        (base / 'installed' / 'Convolver.vst3').mkdir(parents=True)
        (base / 'installed' / 'Convolver.component').mkdir()
        self.project = base / 'saved.rpp'
        patches = [
            mock.patch.object(part_trial.reaper_check, 'reaper_running', lambda: False),
            mock.patch.object(part_trial, 'BUNDLES', (base / 'installed' / 'Convolver.vst3',)),
            mock.patch.object(reaper_part, 'AU_BUNDLE', base / 'installed' / 'Convolver.component'),
            mock.patch.object(part_trial.time, 'sleep', lambda seconds: None),
            mock.patch.dict(
                os.environ,
                {'CONVOLVER_LOG': str(self.log), 'FAKE_PART_AU': str(base / 'installed' / 'Convolver.component')},
            ),
        ]
        for patch in patches:
            patch.start()
            self.addCleanup(patch.stop)

    def run_part(self, part, *extra, version='1.3.0', folder=None, **environment):
        folder = folder or self.base / part
        arguments = [part, '--package', str(self.package), '--folder', str(folder), '--version', version]
        arguments += ['--reaper', str(self.reaper), *extra]
        if part in ('previous', 'upgrade', 'ready'):
            arguments += ['--project', str(self.project)]
        with mock.patch('sys.stdout'), mock.patch.dict(os.environ, environment):
            status = reaper_part.main(arguments)
        results = {}
        if (folder / 'results.tsv').exists():
            for line in (folder / 'results.tsv').read_text(encoding='utf-8').splitlines():
                key, result, detail = line.split('\t')
                self.assertNotIn(key, results, 'a key has one finding')
                results[key] = (result, detail)
        return status, results

    def found(self, results, result):
        return sorted(key for key, (was, _) in results.items() if was == result)

    def test_the_published_release_saves_and_the_new_one_opens_the_project(self):
        status, results = self.run_part('previous', version='1.2.9', FAKE_PART_VERSION='1.2.9')
        self.assertEqual(status, 0)
        self.assertEqual(self.found(results, 'pass'), ['B1', 'B1.window', 'script.previous-version'])
        self.assertEqual(self.found(results, 'fail') + self.found(results, 'skip'), [])
        self.assertTrue(self.project.is_file())
        self.assertIn('-3.0', results['B1.window'][1])

        status, results = self.run_part('upgrade')
        self.assertEqual(status, 0)
        self.assertEqual(self.found(results, 'pass'), ['E1', 'E1.version', 'E1.window', 'E2', 'N.pair'])
        self.assertEqual(self.found(results, 'fail') + self.found(results, 'skip'), [])
        self.assertIn('Convolver 1.3.0 (expected 1.3.0)', results['E1.version'][1])
        self.assertIn('Auto (Estimated)', results['E2'][1])
        self.assertIn('in 1 load(s) before the save and 1 after the reopening', results['N.pair'][1])
        # The project the published release saved is left as it was.
        self.assertEqual(json.loads(self.project.read_text(encoding='utf-8'))['mode'], 0)

    def test_the_ready_part_leaves_a_project_with_the_plug_in_and_no_filter(self):
        status, results = self.run_part('ready')
        self.assertEqual(status, 0)
        self.assertEqual(self.found(results, 'pass'), ['script.project', 'script.ready-version'])
        self.assertEqual(self.found(results, 'fail') + self.found(results, 'skip'), [])
        self.assertTrue(self.project.is_file())
        # The person chooses the filter: the script chose none, and did not wait for one.
        self.assertIn('Status: No filter', results['script.project'][1])
        self.assertIn(f'{self.project.name} saved: yes', results['script.project'][1])
        self.assertIn('Convolver 1.3.0 (expected 1.3.0)', results['script.ready-version'][1])
        # An installed plug-in of another version is not the one the steps by hand would try.
        _, results = self.run_part('ready', folder=self.base / 'old', FAKE_PART_VERSION='1.2.9')
        self.assertEqual(self.found(results, 'fail'), ['script.ready-version'])

    def test_the_ready_part_needs_a_project_to_save(self):
        arguments = ['ready', '--package', str(self.package), '--folder', str(self.base / 'none'), '--version', '1.3.0']
        with mock.patch('sys.stderr'), self.assertRaises(SystemExit):
            reaper_part.main(arguments)
        self.assertFalse((self.base / 'none').exists())

    def test_the_version_is_the_one_the_plug_in_wrote_for_this_reaper(self):
        self.run_part('previous')
        # Another REAPER's plug-in of the right version, at another time, does not count.
        with self.log.open('a', encoding='utf-8') as file:
            file.write(
                '2026-12-29 01:00:00 Convolver 1.3.0 VST3 #1 in REAPER (process 1): Session: Convolver 1.3.0 '
                f'(64-bit Arm), loaded from {self.base}/installed/Convolver.vst3/Contents/MacOS/Convolver.\n'
            )
        _, results = self.run_part('upgrade', FAKE_PART_VERSION='1.2.9')
        self.assertEqual(self.found(results, 'fail'), ['E1.version'])
        self.assertIn('Convolver 1.2.9 (expected 1.3.0)', results['E1.version'][1])
        # A build between releases names its commit after the version.
        _, results = self.run_part('upgrade', folder=self.base / 'again', FAKE_PART_VERSION='1.3.0+g0123456789ab')
        self.assertEqual(results['E1.version'][0], 'pass')
        _, results = self.run_part('upgrade', folder=self.base / 'longer', FAKE_PART_VERSION='1.3.01')
        self.assertEqual(results['E1.version'][0], 'fail')

    def test_a_plug_in_loaded_from_elsewhere_is_not_the_installed_one(self):
        other = self.base / 'elsewhere' / 'Convolver.component'
        other.mkdir(parents=True)
        _, results = self.run_part('intel', FAKE_PART_OS='OSX64', FAKE_PART_AU=str(other))
        self.assertEqual(results['H1.version'][0], 'fail')
        self.assertIn('which is not in', results['H1.version'][1])
        self.assertEqual(results['H2.version'][0], 'pass')

    def test_a_setting_that_does_not_take_is_a_failure_and_the_question_stays(self):
        _, results = self.run_part('previous', FAKE_PART_GAIN_STUCK='1')
        self.assertEqual(self.found(results, 'fail'), ['B1', 'B1.window'])
        self.run_part('previous', folder=self.base / 'good')
        _, results = self.run_part('upgrade', FAKE_PART_DEAF_BYPASS='1')
        self.assertEqual(self.found(results, 'fail'), ['E2'])
        self.assertIn("with Convolver's Bypass parameter on, against the clip itself: Different", results['E2'][1])
        self.assertIn('off again, against the filtered render: Match', results['E2'][1])

    def test_bypass_is_measured_against_the_clip_itself(self):
        self.run_part('previous')
        _, results = self.run_part('upgrade')
        self.assertIn('the filtered render differs from the clip itself: yes', results['E2'][1])
        self.assertIn('on, against the clip itself: Match', results['E2'][1])
        # A filtered render that is the clip itself shows nothing about bypass.
        part = reaper_part.Part.__new__(reaper_part.Part)
        part.package, part.cli, part.session = self.package, self.package / trial.CLI, mock.Mock()
        part.render = lambda name: self.package / trial.CLIP
        passed, said = part.bypass_check('0', 'unfiltered', self.package / trial.CLIP)
        self.assertFalse(passed)
        self.assertIn('differs from the clip itself: no', said)

    def test_an_audio_unit_that_plays_on_under_reapers_bypass_fails(self):
        intel = {'FAKE_PART_OS': 'OSX64', 'FAKE_PART_BUILD': '64-bit x86'}
        _, results = self.run_part('intel', FAKE_PART_DEAF_SWITCH='1', **intel)
        self.assertEqual(self.found(results, 'fail'), ['H1.window'])
        self.assertIn(
            "with REAPER's bypass of the effect on, against the clip itself: Different", results['H1.window'][1]
        )
        self.assertEqual(results['H1'][0], 'pass')

    def test_two_filters_that_come_back_as_one_fail_the_pair(self):
        self.run_part('previous')
        _, results = self.run_part('upgrade', FAKE_PART_PAIR_LOST='1')
        self.assertEqual(self.found(results, 'fail'), ['N.pair'])
        self.assertIn('in 1 load(s) before the save and 0 after the reopening', results['N.pair'][1])
        self.assertIn('against the one before the save: Match', results['N.pair'][1])

    def test_a_preset_tool_that_fails_otherwise_fails_the_pair(self):
        self.run_part('previous')
        _, results = self.run_part('upgrade', FAKE_PART_BANK_BROKEN='1')
        self.assertEqual(self.found(results, 'fail'), ['N.pair'])
        self.assertIn('cannot write', results['N.pair'][1])

    def test_a_release_without_two_filters_to_compare_skips_that_check(self):
        self.run_part('previous')
        _, results = self.run_part('upgrade', FAKE_PART_NO_BANK='1')
        self.assertEqual(self.found(results, 'skip'), ['N.pair'])
        self.assertEqual(self.found(results, 'fail'), [])

    def window_program(self, folder=None):
        """A program that stays until it is stopped, named as the window's
        program is and put in the installed bundle (or in `folder`)."""
        folder = folder or self.base / 'installed' / 'Convolver.vst3' / 'Contents' / 'x86_64-linux'
        folder.mkdir(parents=True, exist_ok=True)
        program = folder / 'convolver-window-qt6'
        # A copy of a shell, which runs under any name. Not of sleep: on
        # Ubuntu 26.04 a copy of sleep under this name was not running
        # when looked for; it seems the system's small tools are one
        # program there, which looks at the name it is started under.
        shell = shutil.which('dash') or shutil.which('bash')
        if not shell:
            self.skipTest('neither dash nor bash stands in for the window program here')
        shutil.copy2(shell, program)
        return program

    def run_window(self, **environment):
        self.count = getattr(self, 'count', 0) + 1
        with mock.patch.object(reaper_part, 'WINDOW_WAIT', 1):
            return self.run_part('window', folder=self.base / f'window-{self.count}', **environment)

    @unittest.skipUnless(sys.platform.startswith('linux'), "the part reads Linux's /proc")
    def test_the_window_on_linux_is_the_bundles_own_program_and_ends_with_the_window(self):
        program = self.window_program()
        picture_tool = executable(self.base / 'tools' / 'import', FAKE_SCREENCAPTURE)
        with mock.patch.object(reaper_part.shutil, 'which', lambda name: str(picture_tool)):
            status, results = self.run_window()
        self.assertEqual(status, 0)
        self.assertEqual(self.found(results, 'pass'), ['script.window.closed', 'script.window.shown'])
        self.assertEqual(self.found(results, 'fail') + self.found(results, 'skip'), [])
        self.assertIn(f'its program: {program} (process ', results['script.window.shown'][1])
        self.assertIn('the screen is in window.png', results['script.window.shown'][1])
        self.assertEqual((self.base / 'window-1' / 'window.png').read_bytes(), b'picture')
        # Without the tool that takes it there is no picture, and the finding stands.
        with mock.patch.object(reaper_part.shutil, 'which', lambda name: None):
            _, results = self.run_window()
        self.assertEqual(results['script.window.shown'][0], 'pass')
        self.assertIn("no picture: ImageMagick's import is not installed", results['script.window.shown'][1])

    @unittest.skipUnless(sys.platform.startswith('linux'), "the part reads Linux's /proc")
    def test_a_window_without_the_bundles_own_program_fails(self):
        self.window_program()
        elsewhere = self.window_program(self.base / 'elsewhere')
        ends_at_once = shutil.which('true')
        with mock.patch.object(reaper_part.shutil, 'which', lambda name: None):
            _, results = self.run_window(FAKE_PART_WINDOW=str(elsewhere))
            self.assertEqual(self.found(results, 'fail'), ['script.window.shown'])
            self.assertIn('which is not one program inside', results['script.window.shown'][1])
            # REAPER says the window is shown, and no program draws it.
            _, results = self.run_window(FAKE_PART_WINDOW='none')
            self.assertEqual(self.found(results, 'fail'), ['script.window.shown'])
            self.assertIn(
                'REAPER says the window is shown: true; its program: none is running', results['script.window.shown'][1]
            )
            # A program that ends at once is not a window.
            gone = self.base / 'gone' / 'convolver-window-qt6'
            gone.parent.mkdir()
            shutil.copy2(ends_at_once, gone)
            _, results = self.run_window(FAKE_PART_WINDOW=str(gone))
            self.assertEqual(self.found(results, 'fail'), ['script.window.shown'])

    @unittest.skipUnless(sys.platform.startswith('linux'), "the part reads Linux's /proc")
    def test_a_window_program_left_running_fails(self):
        self.window_program()
        with mock.patch.object(reaper_part.shutil, 'which', lambda name: None):
            _, results = self.run_window(FAKE_PART_WINDOW_STAYS='1')
        self.assertEqual(self.found(results, 'pass'), ['script.window.shown'])
        self.assertEqual(self.found(results, 'fail'), ['script.window.closed'])
        self.assertIn('1 of its programs still ran', results['script.window.closed'][1])

    def test_the_window_part_is_for_linux_alone(self):
        with mock.patch.object(reaper_part.sys, 'platform', 'darwin'):
            status, results = self.run_window()
        self.assertEqual(status, 0)
        self.assertEqual(self.found(results, 'skip'), ['script.window'])
        self.assertEqual(self.found(results, 'pass') + self.found(results, 'fail'), [])

    def test_the_intel_part_answers_for_both_formats(self):
        status, results = self.run_part('intel', FAKE_PART_OS='OSX64', FAKE_PART_BUILD='64-bit x86 (x64)')
        self.assertEqual(status, 0)
        self.assertEqual(
            self.found(results, 'pass'),
            [
                'H.intel',
                'H1',
                'H1.rate',
                'H1.version',
                'H1.window',
                'H2',
                'H2.rate',
                'H2.version',
                'script.intel-build',
            ],
        )
        self.assertEqual(self.found(results, 'fail') + self.found(results, 'skip'), [])

    def test_a_reaper_for_this_processor_is_not_an_intel_one(self):
        _, results = self.run_part('intel')
        self.assertEqual(self.found(results, 'fail'), ['H.intel', 'script.intel-build'])
        self.assertIn('macOS-arm64', results['H.intel'][1])

    def test_without_an_audio_unit_by_name_its_questions_are_left_for_the_person(self):
        _, results = self.run_part('intel', FAKE_PART_OS='OSX64', FAKE_PART_BUILD='64-bit x86', FAKE_PART_NO_AU='1')
        self.assertEqual(self.found(results, 'skip'), ['H1', 'H1.rate', 'H1.version', 'H1.window'])
        self.assertEqual(self.found(results, 'fail'), [])
        self.assertEqual(results['H2'][0], 'pass')

    def test_an_audio_unit_state_of_another_shape_leaves_its_questions_for_the_person(self):
        intel = {'FAKE_PART_OS': 'OSX64', 'FAKE_PART_BUILD': '64-bit x86'}
        _, results = self.run_part('intel', FAKE_PART_AU_STATE='no list in here', **intel)
        self.assertEqual(self.found(results, 'skip'), ['H1', 'H1.rate', 'H1.version', 'H1.window'])
        self.assertEqual(self.found(results, 'fail'), [])
        self.assertIn('holds no property list; it begins e9030000', results['H1'][1])

    def test_a_saved_state_that_loads_no_filter_leaves_its_questions_for_the_person(self):
        intel = {'FAKE_PART_OS': 'OSX64', 'FAKE_PART_BUILD': '64-bit x86'}
        _, results = self.run_part('intel', FAKE_PART_AU_DEAF='1', **intel)
        self.assertEqual(self.found(results, 'skip'), ['H1', 'H1.rate', 'H1.version', 'H1.window'])
        self.assertEqual(self.found(results, 'fail'), [])
        self.assertIn('loaded no filter (true; No filter)', results['H1'][1])

    def saved_track(self, held, more=b'\x01\x00\x00\x00\x00', width=60):
        data = struct.pack('<12I', 1001, 0, 2, 1, 0, 2, 0, 2, 1, 0, 2, 0) + struct.pack('<I', len(held)) + held + more
        text = base64.b64encode(data).decode()
        lines = ['<TRACK', '  NAME "clip"', '  <FXCHAIN', '    BYPASS 0 0 0', '    <AU "AU: Convolver (Convolver)" 1 2']
        lines += ['      ' + text[at : at + width] for at in range(0, len(text), width)]
        return '\n'.join([*lines, '    >', '    WAK 0 0', '  >', '>', ''])

    def audio_unit_data(self, saved):
        lines = saved.split('\n')
        first = lines.index('    <AU "AU: Convolver (Convolver)" 1 2') + 1
        held = lines[first : lines.index('    >')]
        self.assertTrue(all(line.startswith('      ') and len(line) <= 6 + reaper_part.AU_LINE for line in held))
        self.assertEqual(lines[:first], self.saved_track(b'bplist00').split('\n')[:5])
        self.assertEqual(lines[lines.index('    >') :], ['    >', '    WAK 0 0', '  >', '>', ''])
        return b''.join(base64.b64decode(line.strip()) for line in held)

    def test_a_preset_replaces_the_audio_units_state_in_a_tracks_saved_state(self):
        preset = plistlib.dumps({'name': 'echo', 'data': bytes(range(256)) * 3, 'version': 0})
        for kind in (plistlib.FMT_BINARY, plistlib.FMT_XML):
            with self.subTest(kind=kind):
                before = plistlib.dumps({'name': 'Untitled', 'data': b'none'}, fmt=kind)
                data = self.audio_unit_data(reaper_part.audio_unit_state(self.saved_track(before), preset))
                (length,) = struct.unpack_from('<I', data, 48)
                self.assertEqual(data[:48], struct.pack('<12I', 1001, 0, 2, 1, 0, 2, 0, 2, 1, 0, 2, 0))
                self.assertEqual(data[52 + length :], b'\x01\x00\x00\x00\x00')
                self.assertEqual(data[52:60] == b'bplist00', kind == plistlib.FMT_BINARY)
                self.assertEqual(plistlib.loads(data[52 : 52 + length]), plistlib.loads(preset))

    def test_a_saved_state_of_another_shape_is_refused_with_what_it_holds(self):
        preset = plistlib.dumps({'name': 'echo'})
        held = plistlib.dumps({'name': 'Untitled'}, fmt=plistlib.FMT_BINARY)
        cases = (
            ('<TRACK\n  <FXCHAIN\n    <VST "VST3: Convolver" 1\n      AAAA\n    >\n  >\n>\n', 'holds no Audio Unit'),
            (self.saved_track(b'something else'), 'holds no property list; it begins e9030000'),
            (self.saved_track(held).replace('\n      ', '\n      !', 1), 'is not base64'),
            (self.saved_track(held).replace('\n    >', '', 1).replace('\n  >\n>', ''), 'has no end'),
            (self.short_track(held), 'is not its length'),
        )
        for saved, said in cases:
            with self.subTest(said=said), self.assertRaisesRegex(ValueError, said):
                reaper_part.audio_unit_state(saved, preset)
        with self.assertRaisesRegex(ValueError, 'the preset is no property list'):
            reaper_part.audio_unit_state(self.saved_track(held), b'not a preset')

    def short_track(self, held):
        """A saved state whose number before the property list is larger
        than what follows it."""
        data = struct.pack('<12I', 1001, 0, 2, 1, 0, 2, 0, 2, 1, 0, 2, 0) + struct.pack('<I', len(held) + 50) + held
        text = base64.b64encode(data).decode()
        return '\n'.join(['<TRACK', '    <AU "AU: Convolver (Convolver)" 1 2', '      ' + text, '    >', '>', ''])

    def runs(self):
        listed = subprocess.run(['ps', '-eo', 'args'], capture_output=True, text=True, check=False).stdout
        return [line for line in listed.splitlines() if str(self.reaper) in line]

    def test_a_reaper_that_gives_no_answer_is_stopped_and_what_was_found_is_kept(self):
        self.run_part('previous')
        wait = part_trial.Session.wait
        quick = mock.patch.object(
            part_trial.Session, 'wait', lambda session, number, timeout: wait(session, number, min(timeout, 1.5))
        )
        with quick:
            status, results = self.run_part('upgrade', FAKE_REAPER_HANGS='set')
        self.assertEqual(status, 0)
        self.assertEqual(self.found(results, 'pass'), ['E1', 'E1.version', 'E1.window'])
        self.assertEqual(self.found(results, 'fail'), ['script.stopped'])
        self.assertNotIn('E2', results)
        self.assertFalse(self.runs())

    def test_what_stops_a_part_before_it_starts(self):
        status, results = self.run_part('upgrade')
        self.assertEqual((status, results), (2, {}))
        self.assertFalse((self.base / 'upgrade').exists())
        self.run_part('previous')
        (self.base / 'there').mkdir()
        status, _ = self.run_part('upgrade', folder=self.base / 'there')
        self.assertEqual(status, 2)
        self.assertEqual(list((self.base / 'there').iterdir()), [])
        with mock.patch.object(part_trial.reaper_check, 'reaper_running', lambda: True):
            status, results = self.run_part('upgrade', folder=self.base / 'running')
        self.assertEqual((status, self.found(results, 'skip')), (0, ['script.reaper']))
        with mock.patch.object(part_trial, 'BUNDLES', (self.base / 'none',)):
            status, results = self.run_part('upgrade', folder=self.base / 'no-plug-in')
        self.assertEqual((status, self.found(results, 'skip')), (0, ['script.reaper']))
        self.assertFalse(self.runs())

    def test_the_sound_devices_rate_is_put_back(self):
        self.run_part('previous')
        rate = self.base / 'counter.rate'
        rate.write_text('44100', encoding='utf-8')
        tool = executable(self.base / 'window_tool', FAKE_WINDOW_TOOL)
        reaper = self.reaper.read_text(encoding='utf-8').replace(
            "answer(0, 'ok', 'ready')", f"open({str(rate)!r}, 'w').write('48000')\nanswer(0, 'ok', 'ready')"
        )
        self.reaper.write_text(reaper, encoding='utf-8')
        _, results = self.run_part('upgrade', '--window-tool', str(tool), FAKE_COUNTER=str(self.base / 'counter'))
        self.assertEqual(rate.read_text(encoding='utf-8'), '44100')
        self.assertEqual(results['script.sound-restored'][0], 'info')
        self.assertIn('44100 Hz', results['script.sound'][1])


# A stand-in for trial_host.m as window_part.py uses it: the unit writes its
# Session line to the Convolver log, plays, renders a file whose level
# follows the filter and the Gain, shows a refusal's words in its tree and
# keeps the filter before it. FAKE_WINDOW names what goes wrong: "elsewhere"
# (loaded from another place), "deaf-gain" (the Gain typed does not reach
# the sound), "box-only" (the Gain typed shows in its box and the unit's
# parameter stays at 0), "replaces" (a refused file takes the echo's place), "mute"
# (the unit refuses every block), "hangs" (no answer to render), "hidden"
# (out of sight from the first picture).
FAKE_WINDOW_HOST = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import os, re, struct, sys, time

    def named(path):
        # The part of a path that names the filter: an example's folder for
        # its filter.cfg, otherwise the file alone. Never the folders above.
        folder, name = os.path.split(path)
        return os.path.basename(folder) + '/' + name if name == 'filter.cfg' else name

    wrong = os.environ.get('FAKE_WINDOW', '')
    where = os.environ['FAKE_WINDOW_AU'] if wrong != 'elsewhere' else '/somewhere/else/Convolver.component'
    if wrong == 'no-unit':
        sys.stderr.write('some line of the system\\ncannot make the unit: no such component\\n')
        sys.exit(2)
    # The unit writes where CONVOLVER_LOG says, unless it takes no notice of it.
    log = os.environ['FAKE_OTHER_LOG'] if wrong == 'ignores-log' else os.environ['CONVOLVER_LOG']
    with open(log, 'a', encoding='utf-8') as file:
        file.write(f'2026-12-29 01:00:00 Convolver {os.environ["FAKE_WINDOW_VERSION"]} Audio Unit #1 in trial_host '
                   f'(process {os.getpid()}): Session: Convolver (64-bit Arm), loaded from '
                   f'{where}/Contents/MacOS/Convolver.\\n')
    print('window: content 800 x 600')
    print('this program in front: no')
    print('READY pid=' + str(os.getpid()), flush=True)
    state = {'filter': '', 'refused': '', 'rate': '44100', 'gain': '0', 'typed': None, 'playing': False,
             'view': 'Response', 'appearance': 'system', 'details': wrong == 'details-open', 'sight': True}
    appearances = {'light': 'NSAppearanceNameAqua', 'dark': 'NSAppearanceNameDarkAqua'}
    if wrong == 'high-contrast':
        appearances = {
            name: value.replace('Name', 'NameAccessibilityHighContrast') for name, value in appearances.items()
        }

    def rates(name):
        found = re.findall(r'(?<![0-9])(44100|48000|96000|48|96)(?![0-9])', named(name))
        return {rate if len(rate) > 2 else rate + '000' for rate in found}

    def status():
        if not state['filter']:
            return 'No filter'
        if state['rate'] not in rates(state['filter']):
            return 'Mismatch'
        return 'Active' if state['playing'] else 'Loaded'

    def level():
        if not state['filter'] or status() == 'Mismatch':
            return 1
        gain = 0 if wrong in ('deaf-gain', 'box-only') else float(state['gain'])
        return 8001 + int(gain * 10) + (500 if 'echo-44100' in state['filter'] else 0)

    for line in sys.stdin:
        number, command, *arguments = line.rstrip('\\n').split('\\t')
        with open(os.environ['FAKE_COUNTER'] + '.commands', 'a') as file:
            file.write(' '.join([command, *arguments]) + '\\n')
        problem = None
        if wrong == 'hangs' and command == 'render':
            time.sleep(600)
        if command in ('tree', 'value', 'picture') and not state['sight']:
            problem = 'not in sight: the window is covered'
        elif command == 'sight':
            print('in sight: yes; key window: no; this program in front: no')
        elif command == 'appearance':
            state['appearance'] = 'light' if wrong == 'stays-light' else arguments[0]
            print("the window's appearance is " + appearances[state['appearance']])
        elif command == 'resize':
            size = '900 by 700' if wrong == 'stuck-size' else f'{arguments[0]} by {arguments[1]}'
            print('content now ' + size)
        elif command == 'rate':
            state['rate'] = arguments[0]
            print('started: ' + arguments[0] + ' Hz, 2 output channels')
        elif command == 'play':
            state['playing'] = True
            if wrong == 'fault':
                with open(log, 'a', encoding='utf-8') as file:
                    file.write('2026-12-29 01:00:01 Convolver 1.3.0 Audio Unit #1 in trial_host (process 1): '
                               'Audio fault: the host connected no input.\\n')
            print('playing ' + (os.path.basename(arguments[0]) if arguments else 'its own tone'))
        elif command == 'stop':
            state['playing'] = False
        elif command == 'levels':
            out = 'silence' if not state['playing'] or wrong == 'silent' else '-6.0 dBFS'
            print(f'playing: yes; in: -6.0 dBFS; out: {out}; blocks: 180; refused: {180 if wrong == "mute" else 0}')
        elif command == 'render':
            data = struct.pack('<hh', level(), level())
            header = struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(data), b'WAVE', b'fmt ', 16, 1, 2, 48000,
                                 192000, 4, 16, b'data', len(data))
            open(arguments[0], 'wb').write(header + data)
            print(os.path.basename(arguments[0]) + ': 1008000 frames')
        elif command == 'drop':
            if 'FAKE_RECENT' in os.environ:
                open(os.environ['FAKE_RECENT'], 'a').write(arguments[0] + '\\n')
            suits = state['rate'] in rates(arguments[0])
            if state['filter'] and not suits and wrong != 'replaces':
                state['refused'] = arguments[0]
            else:
                state['filter'], state['refused'] = arguments[0], ''
        elif command == 'tree':
            lines = ['AXWindow title="Convolver trial host"', '  AXStaticText value="' + status() + '"',
                     '  AXStaticText value="' + os.path.basename(state['filter']) + '"',
                     '  AXRadioButton label="' + state['view'] + '" value="1"',
                     '  AXStaticText value="Gain:"', '  AXTextField value="' + state['gain'] + '"']
            if state['details']:
                lines.append('  AXStaticText value="Processing time"')
            if state['refused']:
                # The window's words (tests/smoke/window-text.txt, "refusal").
                still = 'Not playing' if wrong == 'says-not-playing' else 'Still playing'
                if wrong != 'says-nothing-of-the-file':
                    lines.append('  AXStaticText value="Could not load \u201c' + named(state['refused']) + '\u201d."')
                if wrong != 'says-nothing-of-the-echo':
                    lines.append('  AXTextArea label="Filter status details" value="' + still + ' \u201c'
                                 + named(state['filter']) + '\u201d. / The new filter is for 44100 Hz."')
            print('\\n'.join(lines))
        elif command == 'value':
            box = state['gain'] if state['typed'] is None else state['typed']
            name = os.path.basename(state['filter'])
            print({'Status': status(), 'Filter': name, 'Gain (dB)': box, 'Show': state['view']}.get(arguments[0], ''))
        elif command == 'choose' and arguments[0] == 'Show':
            if wrong != 'stuck-view':
                state['view'] = arguments[1]
        elif command == 'disclose':
            state['details'] = not state['details']
            print(arguments[0] + ' is now ' + ('open' if state['details'] else 'closed'))
        elif command == 'type':
            state['typed'] = arguments[0]
        elif command == 'key':
            if arguments[0] == 'return' and state['typed'] is not None:
                state['gain'] = state['typed']
            state['typed'] = None
        elif command == 'parameters':
            print('Gain=' + ('0' if wrong == 'box-only' else state['gain']))
        elif command == 'picture':
            if wrong == 'hidden':
                state['sight'] = False
                problem = 'not in sight: the window is covered'
            else:
                open(arguments[0], 'wb').write(b'picture')
                print(os.path.basename(arguments[0]) + ': 7 bytes')
        print(f'== {number} failed: {problem}' if problem else f'== {number} ok', flush=True)
        if command == 'quit':
            sys.exit(0)
    """
).lstrip()

# A stand-in convolver for it: a render's level follows --gain-db, and two
# files compare equal when their last sample does.
FAKE_WINDOW_CLI = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import struct, sys
    if sys.argv[1] == '--compare':
        same = open(sys.argv[2], 'rb').read()[-4:] == open(sys.argv[3], 'rb').read()[-4:]
        print('Match: no sample differs.' if same else 'Different: samples differ.')
        sys.exit(0 if same else 1)
    arguments = dict(zip(sys.argv[1::2], sys.argv[2::2]))
    level = 8001 + int(float(arguments.get('--gain-db', 0)) * 10)
    data = struct.pack('<hh', level, level)
    header = struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(data), b'WAVE', b'fmt ', 16, 1, 2, 48000, 192000, 4,
                         16, b'data', len(data))
    open(arguments['--output'], 'wb').write(header + data)
    """
).lstrip()


class WindowPart(unittest.TestCase):
    """window_part.py against the stand-in host: what it finds in the
    window, what it keeps, and what it does when the host fails it."""

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix=RATES_IN_A_NAME)
        self.addCleanup(self.directory.cleanup)
        base = pathlib.Path(self.directory.name)
        self.base = base
        self.package = make_package(base / 'Convolver-1.3.0-macos-arm64')
        executable(self.package / window_part.CLI, FAKE_WINDOW_CLI)
        self.host = executable(base / 'trial_host', FAKE_WINDOW_HOST)
        self.log = base / 'Convolver.log'
        self.log.write_text('before the run\n', encoding='utf-8')
        component = base / 'installed' / 'Convolver.component'
        component.mkdir(parents=True)
        self.folder = base / 'window-look'
        patches = [
            mock.patch.object(window_part, 'AU_BUNDLE', component),
            mock.patch.object(part_trial.time, 'sleep', lambda seconds: None),
            mock.patch.object(part_trial.OwnHost, 'still', 0.05),
            mock.patch.object(part_trial.OwnHost, 'out_of_sight', 0.2),
            mock.patch.dict(
                os.environ,
                {
                    'CONVOLVER_LOG': str(self.log),
                    'FAKE_WINDOW_AU': str(component),
                    'FAKE_WINDOW_VERSION': '1.3.0',
                    'FAKE_COUNTER': str(base / 'counter'),
                },
            ),
        ]
        for patch in patches:
            patch.start()
            self.addCleanup(patch.stop)

    def run_part(self, *, version='1.3.0', zipped=None, **environment):
        arguments = ['--package', str(self.package), '--folder', str(self.folder), '--version', version]
        arguments += ['--host-tool', str(self.host)]
        if zipped:
            arguments += ['--zip', str(zipped)]
        with mock.patch('sys.stdout'), mock.patch.dict(os.environ, environment):
            status = window_part.main(arguments)
        results = {}
        if (self.folder / 'results.tsv').exists():
            for line in (self.folder / 'results.tsv').read_text(encoding='utf-8').splitlines():
                key, result, detail = line.split('\t')
                self.assertNotIn(key, results, 'a key has one finding')
                self.assertTrue(key.startswith('window.'), key)
                results[key] = (result, detail)
        return status, results

    def found(self, results, result):
        return sorted(key for key, (was, _) in results.items() if was == result)

    def commands(self):
        return (self.base / 'counter.commands').read_text(encoding='utf-8').splitlines()

    def test_the_window_is_worked_played_through_and_pictured(self):
        status, results = self.run_part()
        self.assertEqual(status, 0)
        self.assertEqual(self.found(results, 'fail'), [])
        self.assertEqual(self.found(results, 'skip'), [])
        for key in (
            'window.opened',
            'window.version',
            'window.drop.loaded',
            'window.plays',
            'window.render',
            'window.keys.return-sets',
            'window.keys.escape-restores',
            'window.gain-render',
            'window.gain-back',
            'window.gain-back-render',
            'window.refusal.said',
            'window.refusal.plays-on',
            'window.list.48000',
            'window.list.96000',
            'window.list.48000-again',
        ):
            self.assertEqual(results[key][0], 'pass', key)
        self.assertIn('Gain at -12 dB typed in the window', results['window.gain-render'][1])
        self.assertIn('Could not load \u201cecho-44100-stereo/filter.cfg\u201d.', results['window.refusal.said'][1])
        self.assertIn('Still playing \u201cecho-48000-stereo/filter.cfg\u201d.', results['window.refusal.said'][1])
        pictures = sorted(path.name for path in (self.folder / 'pictures').iterdir())
        for name in (
            'window-no-filter.png',
            'window-light-response.png',
            'window-light-speakers.png',
            'window-light-reverb.png',
            'window-light-details.png',
            'window-light-technical-details.png',
            'window-dark-response.png',
            'window-dark-speakers.png',
            'window-dark-reverb.png',
            'window-dark-details.png',
            'window-dark-technical-details.png',
            'window-light-refusal.png',
            'window-dark-refusal.png',
            'window-size-small.png',
            'window-size-large.png',
            'window-list-48000.png',
        ):
            self.assertIn(name, pictures)
        trees = sorted(path.name for path in (self.folder / 'trees').iterdir())
        self.assertIn('window-light-technical-details.txt', trees)
        self.assertNotIn('window-dark-response.txt', trees)  # Its text once: dark differs only in colour.
        self.assertIn(
            'Processing time', (self.folder / 'trees/window-light-technical-details.txt').read_text(encoding='utf-8')
        )
        commands = self.commands()
        # The clip plays before the first picture, and the window ends as it began.
        self.assertLess(commands.index(f'play {self.package / window_part.CLIP}'), commands.index('tree'))
        # Every picture but the two of the sizes is drawn at one size, set before the first.
        self.assertLess(
            commands.index('resize 560 580'),
            commands.index('picture ' + str(self.folder / 'pictures/window-no-filter.png')),
        )
        resizes = [command for command in commands if command.startswith('resize')]
        self.assertEqual(resizes, ['resize 560 580', 'resize 560 420', 'resize 1400 900', 'resize 560 580'])
        self.assertEqual(commands[-2:], ['parameters', 'quit'])
        self.assertNotIn('press', {command.split()[0] for command in commands})
        # Its last finding says it reached its end, and the one before that no Audio fault was written.
        self.assertEqual(list(results)[-2:], ['window.no-audio-fault', 'window.finished'])
        self.assertEqual(results['window.finished'][0], 'pass')
        # The unit wrote this run's own Convolver log, and the person's was not written.
        self.assertIn('Session:', (self.folder / 'convolver-log.txt').read_text(encoding='utf-8'))
        self.assertEqual(self.log.read_text(encoding='utf-8'), 'before the run\n')
        self.assertNotIn('window.settings', results)
        self.assertNotIn('window.settings-restored', results)

    def test_the_version_is_the_one_the_unit_wrote_for_this_host(self):
        _, results = self.run_part(version='1.3.1')
        self.assertEqual(results['window.version'][0], 'fail')
        self.assertIn('says it is Convolver 1.3.0 (expected 1.3.1)', results['window.version'][1])
        shutil.rmtree(self.folder)
        _, results = self.run_part(FAKE_WINDOW_VERSION='1.3.0+g1234abc')
        self.assertEqual(results['window.version'][0], 'pass')
        shutil.rmtree(self.folder)
        _, results = self.run_part(FAKE_WINDOW='elsewhere')
        self.assertEqual(results['window.version'][0], 'fail')
        self.assertIn('which is not in', results['window.version'][1])

    def test_a_gain_that_does_not_reach_the_sound_fails_by_its_render(self):
        _, results = self.run_part(FAKE_WINDOW='deaf-gain')
        self.assertEqual(results['window.keys.return-sets'][0], 'pass')
        self.assertEqual(self.found(results, 'fail'), ['window.gain-render'])

    def test_a_gain_that_shows_in_its_box_and_does_not_reach_the_unit_fails(self):
        _, results = self.run_part(FAKE_WINDOW='box-only')
        self.assertEqual(self.found(results, 'fail'), ['window.keys.escape-restores', 'window.keys.return-sets'])
        self.assertIn("the box holds '-9' and the unit reads '0'", results['window.keys.return-sets'][1])
        self.assertEqual(results['window.gain-render'][0], 'skip')

    def test_a_refused_file_that_takes_the_filters_place_fails(self):
        _, results = self.run_part(FAKE_WINDOW='replaces')
        self.assertEqual(self.found(results, 'fail'), ['window.refusal.plays-on', 'window.refusal.said'])

    def test_a_refusal_must_name_the_file_and_say_the_echo_still_plays(self):
        # The echo does play on in each case, as the render shows: only the
        # window's words are wrong, and "not playing" holds "playing" too.
        for wrong in ('says-not-playing', 'says-nothing-of-the-echo', 'says-nothing-of-the-file'):
            _, results = self.run_part(FAKE_WINDOW=wrong)
            self.assertEqual(self.found(results, 'fail'), ['window.refusal.said'], wrong)
            self.assertEqual(results['window.refusal.plays-on'][0], 'pass', wrong)

    def test_a_unit_that_refuses_its_blocks_fails(self):
        _, results = self.run_part(FAKE_WINDOW='mute')
        self.assertEqual(self.found(results, 'fail'), ['window.plays'])
        self.assertIn('refused: 180', results['window.plays'][1])

    def test_a_unit_that_plays_silence_fails(self):
        _, results = self.run_part(FAKE_WINDOW='silent')
        self.assertEqual(self.found(results, 'fail'), ['window.plays'])
        self.assertIn('out: silence; blocks: 180; refused: 0', results['window.plays'][1])

    def test_an_audio_fault_in_the_runs_own_log_fails(self):
        _, results = self.run_part(FAKE_WINDOW='fault')
        self.assertEqual(self.found(results, 'fail'), ['window.no-audio-fault'])
        self.assertIn('Audio fault: the host connected no input.', results['window.no-audio-fault'][1])

    def run_again(self, **environment):
        """Another run in a new folder, for a test that makes several."""
        shutil.rmtree(self.folder, ignore_errors=True)
        (self.base / 'counter.commands').unlink(missing_ok=True)
        return self.run_part(**environment)[1]

    def test_a_command_the_window_did_not_follow_fails(self):
        # Each finding judges what the window then was, not that the command was sent.
        # Technical details open before it was opened: the first click closes it.
        results = self.run_again(FAKE_WINDOW='details-open')
        self.assertEqual(self.found(results, 'fail'), ['window.technical-details.light'])
        self.assertIn(
            'is now closed (expected: Technical details is now open)', results['window.technical-details.light'][1]
        )
        self.assertNotIn('window.picture.light-technical-details', results)
        self.assertEqual(results['window.technical-details.dark'][0], 'pass')
        # A size that did not take. The large one is whatever the screen allows.
        results = self.run_again(FAKE_WINDOW='stuck-size')
        self.assertEqual(self.found(results, 'fail'), ['window.size.back', 'window.size.small', 'window.size.usual'])
        self.assertIn('content now 900 by 700 (expected: content now 560 by 580)', results['window.size.usual'][1])
        self.assertEqual(results['window.size.large'][0], 'pass')
        self.assertNotIn('window.picture.size-small', results)
        # An appearance that did not change.
        results = self.run_again(FAKE_WINDOW='stays-light')
        self.assertEqual(self.found(results, 'fail'), ['window.appearance.dark', 'window.refusal.appearance.dark'])
        self.assertNotIn('window.picture.dark-response', results)
        self.assertNotIn('window.picture.dark-refusal', results)
        # With Increase Contrast on, macOS gives the two appearances longer names.
        results = self.run_again(FAKE_WINDOW='high-contrast')
        self.assertEqual(self.found(results, 'fail'), [])
        self.assertIn('HighContrastDarkAqua', results['window.appearance.dark'][1])
        self.assertIn('window.picture.dark-response', results)
        # A view that was not chosen is not pictured as if it were.
        results = self.run_again(FAKE_WINDOW='stuck-view')
        self.assertEqual(results['window.show.light.Speakers.chosen'][0], 'fail')
        self.assertIn("'Response' chosen", results['window.show.light.Speakers.chosen'][1])
        self.assertNotIn('window.picture.light-speakers', results)
        self.assertEqual(results['window.show.light.Response.chosen'][0], 'pass')

    def test_technical_details_must_bring_its_text(self):
        results = self.run_again()
        self.assertEqual(results['window.technical-details.light.says'][0], 'pass')
        self.assertNotIn('window.technical-details.dark.says', results)  # The text is read once, in light.
        # Open by the host's word, but the text is the same as with it closed.
        with mock.patch.object(window_part, 'DETAILS_HOLDS', 'A row that is not there'):
            results = self.run_again()
        self.assertEqual(self.found(results, 'fail'), ['window.technical-details.light.says'])

    def test_a_host_that_gives_no_answer_is_stopped_and_what_was_found_is_kept(self):
        with mock.patch.object(part_trial.OwnHost, 'patience', 0.5):
            status, results = self.run_part(FAKE_WINDOW='hangs')
        self.assertEqual(status, 0)
        self.assertEqual(self.found(results, 'fail'), ['window.stopped'])
        self.assertEqual(results['window.plays'][0], 'pass')
        self.assertEqual(self.commands()[-1].split()[0], 'render')  # Nothing was sent after it.
        self.assertNotIn('window.finished', results)  # So the smoke test does not count the window as looked at.

    def test_a_host_that_cannot_make_the_unit_says_why_in_the_finding(self):
        status, results = self.run_part(FAKE_WINDOW='no-unit')
        self.assertEqual(status, 0)
        self.assertEqual(self.found(results, 'fail'), ['window.opened'])
        detail = results['window.opened'][1]
        self.assertIn('it ended with status 2', detail)
        self.assertIn('cannot make the unit: no such component', detail)
        self.assertNotIn('window.finished', results)

    def test_a_window_out_of_sight_is_not_read_and_the_rest_is_skipped(self):
        status, results = self.run_part(FAKE_WINDOW='hidden')
        self.assertEqual(status, 0)
        self.assertEqual(self.found(results, 'fail'), [])
        self.assertEqual(self.found(results, 'skip'), ['window.out-of-sight'])
        self.assertNotIn('window.render', results)
        self.assertNotIn('window.finished', results)
        self.assertEqual(self.commands()[-1], 'quit')

    def test_convolvers_own_lists_are_the_persons_to_change(self):
        # The unit keeps its lists beside this run's log. A list of the person's that changes
        # meanwhile was changed by another program, a host left open, and is left as it is.
        recent = self.base / 'recent-filters.txt'  # Beside the log that the person's CONVOLVER_LOG names.
        recent.write_text('/music/mine.cfg\n', encoding='utf-8')
        _, results = self.run_part(FAKE_RECENT=str(recent))
        self.assertIn('/music/mine.cfg\n', recent.read_text(encoding='utf-8'))
        self.assertNotEqual(recent.read_text(encoding='utf-8'), '/music/mine.cfg\n')
        self.assertEqual(results['window.settings'][0], 'info')
        self.assertIn('by another program, and left as they are', results['window.settings'][1])
        self.assertNotIn('window.settings-restored', results)

    def test_a_unit_that_takes_no_notice_of_the_log_has_the_lists_put_back(self):
        recent = self.base / 'recent-filters.txt'
        recent.write_text('/music/mine.cfg\n', encoding='utf-8')
        other = self.base / 'other.log'
        _, results = self.run_part(FAKE_WINDOW='ignores-log', FAKE_RECENT=str(recent), FAKE_OTHER_LOG=str(other))
        self.assertEqual(recent.read_text(encoding='utf-8'), '/music/mine.cfg\n')
        self.assertEqual(results['window.settings-restored'][0], 'info')
        self.assertIn('the unit did not write convolver-log.txt', results['window.settings-restored'][1])
        # And its version cannot be read, which is a failed finding.
        self.assertEqual(results['window.version'][0], 'fail')
        self.assertIn('window.no-audio-fault', self.found(results, 'fail'))

    def test_the_lists_are_looked_at_even_when_closing_the_host_is_interrupted(self):
        recent = self.base / 'recent-filters.txt'
        recent.write_text('/music/mine.cfg\n', encoding='utf-8')
        other = self.base / 'other.log'

        def interrupted(host, *, ask=True):
            host.process.kill()
            host.process.wait()
            raise KeyboardInterrupt('Control-C')

        environment = {'FAKE_WINDOW': 'ignores-log', 'FAKE_RECENT': str(recent), 'FAKE_OTHER_LOG': str(other)}
        with mock.patch.object(part_trial.OwnHost, 'close', interrupted):
            status, _results = self.run_part(**environment)
        self.assertEqual(status, 130)
        self.assertEqual(recent.read_text(encoding='utf-8'), '/music/mine.cfg\n')

    def test_what_stops_it_before_it_starts(self):
        self.folder.mkdir()
        self.assertEqual(self.run_part()[0], 2)
        self.folder.rmdir()
        (self.package / window_part.ECHO_44 / 'filter.cfg').unlink()
        self.assertEqual(self.run_part()[0], 2)
        self.assertFalse(self.folder.exists())

    def test_a_host_that_cannot_be_started_is_a_skip(self):
        self.host.unlink()
        status, results = self.run_part()
        self.assertEqual(status, 0)
        self.assertEqual(self.found(results, 'skip'), ['window.not-started'])

    def test_the_zip_holds_the_findings_pictures_and_text_and_nothing_else(self):
        target = self.base / 'window-look.zip'
        target.write_text('an earlier run', encoding='utf-8')
        status, results = self.run_part(zipped=target)
        self.assertEqual(status, 0)
        with zipfile.ZipFile(target) as archive:
            names = archive.namelist()
            findings = archive.read('window-look/findings.tsv').decode('utf-8')
        self.assertEqual(findings, (self.folder / 'results.tsv').read_text(encoding='utf-8'))
        self.assertIn('window-look/pictures/window-light-response.png', names)
        self.assertIn('window-look/trees/window-light-technical-details.txt', names)
        self.assertIn('window-look/convolver-log.txt', names)
        # Not the renders, nor what the host printed.
        self.assertTrue(any(path.suffix == '.wav' for path in self.folder.iterdir()))
        for name in names:
            self.assertRegex(
                name,
                r'^window-look/(findings\.tsv|convolver-log\.txt|pictures/window-[a-z0-9-]+\.png|trees/window-.+\.txt)$',
            )
        self.assertFalse(target.with_name('window-look.zip.partial').exists())
        # The comparison reads it, and a run agrees with itself.
        with mock.patch('sys.stdout'):
            self.assertEqual(window_compare.main([str(target), str(self.folder)]), 0)
        self.assertEqual(results['window.opened'][0], 'pass')

    def test_a_zip_that_cannot_be_written_is_said_and_the_findings_stay(self):
        target = self.base / 'no-such-folder' / 'window-look.zip'
        status, results = self.run_part(zipped=target)
        self.assertEqual(status, 0)
        self.assertEqual(results['window.opened'][0], 'pass')
        self.assertFalse(target.exists())


def png(width, height):
    return (
        b'\x89PNG\r\n\x1a\n' + (13).to_bytes(4, 'big') + b'IHDR' + width.to_bytes(4, 'big') + height.to_bytes(4, 'big')
    )


DETAILS_ROWS = (
    'Filter source /Users/runner/work/_temp/package/examples/echo-48000-stereo/filter.cfg (request 1 in the log)',
    'Host block size up to 512 frames (10.7 ms)',
    'Processing time 2523 blocks, 27 s of audio, since the host last started the plug-in',
    "Average block 0.047 ms (0.4% of the audio's time)",
    "Longest block 1.81 ms (17% of 10.67 ms, the host's largest block)",
    'Blocks over 10.67 ms none',
    "About these figures Convolver's own",
    (
        'Software Convolver 1.6.6 (arm64), FFT backend vDSP (macOS 26.7.3), CPU kernels NEON, process 3015, host '
        'program trial_host, loaded from /Users/runner/Library/Audio/Plug-Ins/Components/Convolver.component/'
        'Contents/MacOS/Convolver; sound files read with libsndfile 1.2.2.'
    ),
    'Log /Users/runner/work/_temp/run/work/window-look/convolver-log.txt',
)
TREE = f"""\
AXWindow label="Convolver trial host"
  AXStaticText value="Loaded"
  AXRadioGroup value="<NSAccessibilitySegment: 0xc1cfcd7d0>"
  AXStaticText value="Peak \u221224.1 dBFS on Out 1 in 26 s; no samples over full scale"
  AXStaticText value="\u221228.6 dBFS now, peak \u221224.1 dBFS"
  AXStaticText value="Convolver 1.6.6, Audio Unit #1 in trial_host"
  AXStaticText value="{' / '.join(DETAILS_ROWS)}"
  AXButton label="Copy Diagnostics"
"""
SUGGESTION = (
    'Suggestion the longest block took more than half of 10.67 ms: a larger Latency uses less processor time per block.'
)
# The same window on another Mac, a release later, at another moment.
TREE_LATER = (
    TREE.replace('0xc1cfcd7d0', '0x7f8a12c0')
    .replace('in 26 s;', 'in 1 min 4 s;')
    .replace('\u221228.6 dBFS now', 'no audio now')
    .replace('peak \u221224.1', 'peak \u22123.0')
    .replace('Convolver 1.6.6, Audio Unit #1', 'Convolver 1.7.0, Audio Unit #3')
    .replace('/Users/runner/work/_temp/package/', '/Users/jrp/Downloads/smoke 1.7.0/work/arm64/')
    .replace('request 1 in', 'request 12 in')
    .replace('2523 blocks, 27 s', '90211 blocks, 16 min 2 s')
    .replace('0.047 ms (0.4%', '0.21 ms (2.0%')
    .replace('1.81 ms (17% of', '6.02 ms (56% of')
    .replace('Blocks over 10.67 ms none', 'Blocks over 10.67 ms 2 of 90211')
    .replace(' / About these', f' / {SUGGESTION} / About these')
    .replace('Convolver 1.6.6 (arm64)', 'Convolver 1.7.0 (arm64)')
    .replace('vDSP (macOS 26.7.3)', 'vDSP (macOS 27.3.1)')
    .replace('process 3015', 'process 34400')
    .replace('libsndfile 1.2.2', 'libsndfile 1.3.0')
    .replace('/Users/runner/Library', '/Users/jrp/Library')
    .replace('/Users/runner/work/_temp/run/work/window-look/', '/Users/jrp/Downloads/smoke 1.7.0/work/window-look/')
)


class WindowCompare(unittest.TestCase):
    """window_compare.py: what the window says now against what was kept."""

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix=RATES_IN_A_NAME)
        self.addCleanup(self.directory.cleanup)
        self.base = pathlib.Path(self.directory.name)

    def look(self, name, trees, pictures=None):
        folder = self.base / name
        (folder / 'trees').mkdir(parents=True)
        (folder / 'pictures').mkdir()
        for state, text in trees.items():
            (folder / 'trees' / f'window-{state}.txt').write_text(text, encoding='utf-8')
        for state, size in (pictures or {}).items():
            (folder / 'pictures' / f'window-{state}.png').write_bytes(png(*size))
        (folder / 'results.tsv').write_text('window.opened\tpass\tdone\n', encoding='utf-8')
        return folder

    def compare(self, *arguments):
        output = io.StringIO()
        with contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
            status = window_compare.main([str(argument) for argument in arguments])
        return status, output.getvalue()

    def test_what_changes_at_every_run_is_not_a_difference(self):
        self.assertNotEqual(TREE, TREE_LATER)
        before = self.look('before', {'light-details': TREE}, {'light-details': (1120, 1156)})
        after = self.look('after', {'light-details': TREE_LATER}, {'light-details': (1120, 1156)})
        status, output = self.compare(before, after)
        self.assertEqual(status, 0, output)
        self.assertIn('== light-details: the same', output)
        self.assertIn('== pictures: 1 in this run, names and sizes as before', output)
        self.assertIn('Nothing differs.', output)

    def test_a_changed_label_a_lost_state_and_a_new_size_are_each_said(self):
        before = self.look(
            'before',
            {'light-response': TREE, 'refusal': TREE},
            {'light-response': (1120, 1156), 'size-small': (1120, 840)},
        )
        changed = TREE_LATER.replace('label="Copy Diagnostics"', 'label="Copy Report"').replace('"Loaded"', '"Active"')
        after = self.look(
            'after',
            {'light-response': changed, 'list-48000': TREE},
            {'light-response': (1120, 1200), 'dark-refusal': (1120, 1156)},
        )
        status, output = self.compare(before, after)
        self.assertEqual(status, 1, output)
        self.assertIn('== light-response: 4 line(s) differ, - before and + now', output)
        self.assertNotIn('-  AXStaticText value="Filter source', output)
        self.assertIn('-  AXButton label="Copy Diagnostics"', output)
        self.assertIn('+  AXButton label="Copy Report"', output)
        self.assertIn('+  AXStaticText value="Active"', output)
        self.assertIn('== refusal: kept from before, and not in this run', output)
        self.assertIn('== list-48000: new in this run', output)
        self.assertIn('light-response: 1120 by 1156 before, 1120 by 1200 now', output)
        self.assertIn('size-small: 1120 by 840 before, and not drawn in this run', output)
        self.assertIn('dark-refusal: new in this run, 1120 by 1156', output)
        self.assertIn('6 thing(s) differ.', output)

    def test_keep_replaces_what_was_kept_with_steady_text(self):
        kept = self.base / 'kept' / 'window-text.txt'
        first = self.look('first', {'light-details': TREE, 'refusal': TREE}, {'light-details': (1120, 1156)})
        status, output = self.compare(kept, first, '--keep')
        self.assertEqual(status, 0, output)
        self.assertIn('Nothing was kept', output)
        text = kept.read_text(encoding='utf-8')
        self.assertTrue(text.startswith('== pictures\nlight-details\t1120 by 1156\n== light-details\nAXWindow'), text)
        self.assertIn('\n== refusal\nAXWindow', text)
        for gone in ('runner', '1.6.6', '0xc1cfcd7d0', '2523', '26.7.3', '\u221224.1'):
            self.assertNotIn(gone, text)
        self.assertIn('Filter source …/examples/echo-48000-stereo/filter.cfg (request N in the log)', text)
        self.assertIn('Log …/convolver-log.txt', text)
        self.assertIn(
            'Software Convolver X.Y.Z (arm64), FFT backend vDSP (macOS N), CPU kernels NEON, process N, host program '
            'trial_host, loaded from ~/Library/Audio/Plug-Ins/Components/Convolver.component/Contents/MacOS/Convolver; '
            'sound files read with libsndfile N.',
            text,
        )
        self.assertEqual(sorted(path.name for path in kept.parent.iterdir()), ['window-text.txt'])
        # The next release: compared with what was kept, then kept in its place.
        changed = TREE_LATER.replace('"Loaded"', '"Active"')
        later = self.look('later', {'light-details': changed, 'refusal': changed}, {'light-details': (1120, 1156)})
        status, output = self.compare(kept, later, '--keep')
        self.assertEqual(status, 1, output)
        self.assertIn('+  AXStaticText value="Active"', output)
        self.assertIn('"Active"', kept.read_text(encoding='utf-8'))
        status, output = self.compare(kept, later)
        self.assertEqual(status, 0, output)

    def test_keep_does_not_shrink_what_is_kept_to_a_run_that_ended_early(self):
        kept = self.base / 'window-text.txt'
        whole = self.look(
            'whole', {'light-details': TREE, 'refusal': TREE}, {'light-details': (1120, 1156), 'refusal': (1120, 1156)}
        )
        self.assertEqual(self.compare(kept, whole, '--keep')[0], 0)
        before = kept.read_text(encoding='utf-8')
        for name, trees, pictures, gone in (
            ('no-state', {'light-details': TREE}, {'light-details': (1120, 1156), 'refusal': (1120, 1156)}, 'refusal'),
            ('no-picture', {'light-details': TREE, 'refusal': TREE}, {'light-details': (1120, 1156)}, 'refusal'),
        ):
            with self.subTest(name=name):
                status, output = self.compare(kept, self.look(name, trees, pictures), '--keep')
                self.assertEqual(status, 2, output)
                self.assertIn(f'Not kept: this run lacks {gone}', output)
                self.assertIn('and not', output)  # The differences are still printed.
                self.assertEqual(kept.read_text(encoding='utf-8'), before)

    def test_differences_a_reader_should_see_are_not_left_out(self):
        before = self.look('before', {'light-details': TREE})
        for what, old, new in (
            ('the FFT backend', 'FFT backend vDSP', 'FFT backend pffft'),
            ('the processor it was built for', '(arm64)', '(x86_64)'),
            ('the CPU kernels', 'CPU kernels NEON', 'CPU kernels portable'),
            ('no blocks measured', '2523 blocks, 27 s of audio,', 'no real-time blocks measured'),
            ('a log that could not be written', 'convolver-log.txt', 'convolver-log.txt (could not be written)'),
            ('samples over full scale', 'no samples over full scale', '3 samples over full scale'),
        ):
            with self.subTest(what=what):
                self.assertIn(old, TREE)
                after = self.look(f'after {what}', {'light-details': TREE.replace(old, new)})
                status, output = self.compare(before, after)
                self.assertEqual(status, 1, output)

    def test_the_folders_in_front_of_a_name_do_not_take_the_rows_between_two_files(self):
        row = (
            '  AXStaticText value="Filter source /Volumes/Music/room.cfg (request 1 in the log) / Out 1 In 1 / '
            'Refused file /Users/runner/package/examples/echo-44100-stereo/filter.cfg / Log /tmp/x/convolver-log.txt"'
        )
        self.assertEqual(
            window_compare.steady(row),
            '  AXStaticText value="Filter source /Volumes/Music/room.cfg (request N in the log) / Out 1 In 1 / '
            'Refused file …/examples/echo-44100-stereo/filter.cfg / Log …/convolver-log.txt"',
        )
        # A folder whose name holds a space is still a folder.
        spaced = '"/Users/jrp/Downloads/smoke 1.7.0/work/arm64/examples/echo-48000-stereo/filter.cfg"'
        self.assertEqual(window_compare.steady(spaced), '"…/examples/echo-48000-stereo/filter.cfg"')

    def test_only_the_group_that_holds_the_late_notice_is_left_out(self):
        lines = [
            'AXWindow',
            '  AXGroup disabled',
            '    AXStaticText value="Kept, though its group holds the notice\'s group"',
            '    AXGroup disabled',
            '      AXImage label="info"',
            '      AXStaticText value="Convolver has run late, so the sound may have clicked."',
            '    AXButton label="Also kept"',
        ]
        kept, late = window_compare.pruned(lines)
        self.assertTrue(late)
        self.assertEqual(kept, [lines[0], lines[1], lines[2], lines[6]])

    def test_scroll_bars_and_the_late_notice_are_left_out_and_the_notice_is_named(self):
        calm = """\
AXWindow label="Convolver trial host"
  AXScrollArea disabled
    AXGroup disabled
      AXImage label="error"
      AXStaticText value="Could not load the file."
    AXStaticText value="Show:"
    AXScrollArea label="Speakers" disabled
      AXRadioButton label="Out 1"
  AXButton
"""
        busy = """\
AXWindow label="Convolver trial host"
  AXScrollArea disabled
    AXGroup disabled
      AXImage label="info"
      AXStaticText value="Convolver has run late, so the sound may have clicked."
      AXScrollArea disabled
        AXTextArea label="Filter status details" value=" Fix: Choose a larger Latency, below."
        AXScrollBar value="0"
          AXValueIndicator value="0" disabled
          AXButton disabled
    AXGroup disabled
      AXImage label="error"
      AXStaticText value="Could not load the file."
    AXStaticText value="Show:"
    AXScrollArea label="Speakers" disabled
      AXRadioButton label="Out 1"
      AXScrollBar value="0"
        AXValueIndicator value="0" disabled
        AXButton disabled
  AXButton
"""
        before = self.look('before', {'refusal': calm, 'light-response': calm})
        after = self.look('after', {'refusal': busy, 'light-response': calm})
        status, output = self.compare(before, after)
        self.assertEqual(status, 0, output)
        self.assertIn('== refusal: the same', output)
        self.assertIn('== the notice that Convolver has run late showed in: refusal.', output)
        # The other notice, and the button that is no part of a scroll bar, stay.
        texts, _pictures, late = window_compare.read(after)
        self.assertEqual(late, ['refusal'])
        self.assertEqual(texts['refusal'], calm.splitlines())
        # Kept, it is the calm text, and reads back the same.
        kept = self.base / 'window-text.txt'
        self.compare(kept, after, '--keep')
        self.assertNotIn('run late', kept.read_text(encoding='utf-8'))
        self.assertNotIn('AXScrollBar', kept.read_text(encoding='utf-8'))
        self.assertEqual(self.compare(kept, before)[0], 0)

    def test_the_text_kept_in_the_repository_is_as_this_script_keeps_it(self):
        kept = ROOT / 'tests' / 'smoke' / 'window-text.txt'
        texts, pictures, _late = window_compare.read(kept)
        again = self.base / 'again.txt'
        window_compare.keep(again, (texts, pictures, []))
        self.assertEqual(again.read_text(encoding='utf-8'), kept.read_text(encoding='utf-8'))
        # The states the script draws and reads today.
        for state in ('no-filter', 'light-response', 'light-speakers', 'light-details', 'light-technical-details'):
            self.assertIn(state, texts)
            self.assertIn(state, pictures)
        self.assertIn('refusal', texts)

    def test_a_zip_is_read_as_its_folder_is(self):
        folder = self.look('look', {'light-details': TREE}, {'light-details': (1120, 1156)})
        archive = self.base / 'window-look.zip'
        self.assertTrue(window_part.zipped(folder, archive))
        other = self.look(
            'other', {'light-details': TREE.replace('"Loaded"', '"No filter"')}, {'light-details': (1120, 1156)}
        )
        self.assertEqual(self.compare(folder, archive)[0], 0)
        status, output = self.compare(archive, other)
        self.assertEqual(status, 1)
        self.assertIn('+  AXStaticText value="No filter"', output)

    def test_what_cannot_be_compared_is_said(self):
        folder = self.look('look', {'light-details': TREE})
        empty = self.base / 'empty'
        empty.mkdir()
        file = self.base / 'notes.txt'
        file.write_text('not kept by this script', encoding='utf-8')
        for before, after, why in (
            (empty, folder, 'holds no accessibility text'),
            (folder, self.base / 'absent', 'is not there'),
            (folder, file, 'it is not text this script kept, nor a ZIP'),
            (self.base / 'absent', folder, 'is not there'),
        ):
            status, output = self.compare(before, after)
            self.assertEqual(status, 2, output)
            self.assertIn(why, output)
        # --keep writes only a file of its own keeping, or a new one.
        status, output = self.compare(file, folder, '--keep')
        self.assertEqual(status, 2, output)
        self.assertEqual(file.read_text(encoding='utf-8'), 'not kept by this script')
        status, output = self.compare(empty, folder, '--keep')
        self.assertEqual(status, 2, output)
        self.assertIn('--keep writes the text file it keeps', output)
        self.assertEqual(list(empty.iterdir()), [])


# A stand-in for scripts/mac_smoke.sh under rehearsal: it uses what the
# rehearsal put in its way as the smoke test does (the receipt, `open` of a
# package, `screencapture`, an answer read from the terminal) and writes
# results from them. FAKE_SMOKE says how it ends.
FAKE_SMOKE = r"""#!/bin/bash
DIR=$1
[ -z "$2" ] || { echo "a run ID was given: $2"; exit 2; }
[ "${FAKE_SMOKE:-}" != silent ] || exit 5
receipt="$DIR/macos-arm64/macos-arm64-candidate.json"
read_receipt() { /usr/bin/env python3 -c "import json, sys; r = json.load(open(sys.argv[1])); print($1)" "$receipt"; }
version=$(read_receipt 'r["version"]') || exit 3
pkg="$DIR/macos-arm64/Convolver-$version-macos-arm64.pkg"
[ -f "$pkg" ] && [ -f "$DIR/macos-x86_64/Convolver-$version-macos-x86_64.pkg" ] || { echo "no signed names"; exit 4; }
signed=$(read_receipt 'r["platform"]["signed"] and r["platform"]["notarized"]')
open "$pkg" >"$DIR/opened.txt" 2>&1
screencapture -i "$DIR/shot.png"
read -r answer
tab=$(printf '\t')
row() { local IFS="$tab"; printf '%s\n' "$*" >>"$DIR/smoke-results.tsv"; }
row fact format 1
for fact in mode:short version:"$version" source_commit:abc previous:"${3:-latest}" os_build:25A1 macos:26.1 \
  architecture:arm64 cpu:M REAPER:"${FAKE_SMOKE_REAPER:-none}" GarageBand:none look_list:0; do
  row fact "${fact%%:*}" "${fact#*:}"
done
row check A.arm "$([ "$signed" = True ] && echo pass || echo fail)" "receipt" ""
row check A.intel pass "receipt" ""
row check "A.gatekeeper.$(basename "$pkg")" fail "Gatekeeper" ""
for key in C.vst3 C.au H.vst3 H.au J.log; do row check "$key" pass "$key" ""; done
# What the smoke test reads in the Convolver log only for a step answered ok.
row check F1.rate skip "REAPER runs it at 48000 Hz (the Convolver log)" "F1 was not answered ok"
if [ -n "${FAKE_SMOKE_REAPER:-}" ]; then
  row check D.render1 pass "Native REAPER render" ""
  for key in B1 E1 script.ready.project H2; do row check "$key" pass "REAPER by script: $key" "read"; done
else
  row check D.render1 skip "Native REAPER render" "Checker or REAPER unavailable"
fi
case "${FAKE_SMOKE:-}" in
  window-fails) row check window.gain.typed fail "Window by script: window.gain.typed" "still 0" ;;
  *) row check window.look pass "Window by script" "89 findings passed, and the script reached its end" ;;
esac
row answer C1 "$answer" "Installed without a warning?" ""
echo "token: ${GH_TOKEN:-none}" >"$DIR/token.txt"
[ "${FAKE_SMOKE:-}" = stops ] && exit 1
[ "${FAKE_SMOKE:-}" = hangs ] && sleep 30
row finished
"""


class Rehearsal(unittest.TestCase):
    """scripts/smoke/rehearsal.py: the release smoke test on a CI Mac, with
    stand-ins for the person and for signing, and its verdict."""

    def setUp(self):
        self.tmp = pathlib.Path(self.enterContext(tempfile.TemporaryDirectory(prefix=RATES_IN_A_NAME)))
        self.candidates = self.tmp / 'run'
        self.folder = self.tmp / 'rehearsal'
        self.releases = [
            {'tag_name': 'v1.7.0', 'draft': True, 'prerelease': False},
            {'tag_name': 'v1.6.1', 'draft': False, 'prerelease': True},
            {'tag_name': 'v1.6.0', 'draft': False, 'prerelease': False},
            {'tag_name': 'v1.5.0', 'draft': False, 'prerelease': False},
            {'tag_name': 'v1.4.99', 'draft': False, 'prerelease': False},
        ]

    def candidate(self, platform, *, signed=False, folder=None):
        folder = folder or self.candidates / f'candidate-{platform}'
        folder.mkdir(parents=True, exist_ok=True)
        pkg = f'Convolver-1.6.0-{platform}{"" if signed else "-unsigned"}.pkg'
        names = [pkg, f'Convolver-1.6.0-{platform}.zip']
        for name in names:
            (folder / name).write_bytes(name.encode())
        record = {
            'version': '1.6.0',
            'source_commit': 'a' * 40,
            'assets': [{'name': name, 'sha256': 'x'} for name in names],
            'platform': {
                'signed': signed,
                'notarized': signed,
                'installer_evidence': {pkg: {'signed': signed, 'notarized': signed}},
            },
        }
        (folder / f'{platform}-candidate.json').write_text(json.dumps(record), encoding='utf-8')
        return folder

    def results(self, *rows, facts=(), finished=True):
        lines = [('fact', 'format', '1')]
        given = {'mode': 'short', 'version': '1.6.0', 'source_commit': 'a', 'previous': '1.5.0', 'look_list': '0'}
        given.update(os_build='25A1', macos='26.1', architecture='arm64', cpu='M', REAPER='none', GarageBand='none')
        given.update(facts)
        lines += [('fact', key, value) for key, value in given.items()]
        lines += [('check', key, 'pass', key, '') for key in rehearsal.NEEDED]
        lines += rows
        if finished:
            lines.append(('finished',))
        return ''.join('\t'.join(line) + '\n' for line in lines)

    def test_unsigned_candidates_are_copied_under_the_names_of_signed_ones(self):
        self.candidate('macos-arm64')
        self.candidate('macos-x86_64')
        self.assertEqual(rehearsal.prepare(self.candidates, self.folder), (True, '1.6.0'))
        for platform in ('macos-arm64', 'macos-x86_64'):
            folder = self.folder / platform
            record = json.loads((folder / f'{platform}-candidate.json').read_text(encoding='utf-8'))
            names = [asset['name'] for asset in record['assets']]
            self.assertEqual(names, [f'Convolver-1.6.0-{platform}.pkg', f'Convolver-1.6.0-{platform}.zip'])
            self.assertEqual(
                sorted(path.name for path in folder.iterdir()), sorted([*names, f'{platform}-candidate.json'])
            )
            self.assertEqual((record['platform']['signed'], record['platform']['notarized']), (True, True))
            self.assertEqual(list(record['platform']['installer_evidence']), [names[0]])
            self.assertEqual((folder / names[0]).read_bytes(), f'Convolver-1.6.0-{platform}-unsigned.pkg'.encode())
        # The originals are left as the run uploaded them.
        self.assertTrue((self.candidates / 'candidate-macos-arm64/Convolver-1.6.0-macos-arm64-unsigned.pkg').is_file())
        self.assertEqual(
            (self.folder / 'answers.txt').read_text(encoding='utf-8').split(), ['skip'] * rehearsal.ANSWERS
        )
        for tool in ('open', 'screencapture'):
            self.assertTrue(os.access(self.folder / 'stand-ins' / tool, os.X_OK), tool)
        self.assertIn('not a smoke test', (self.folder / 'REHEARSAL.txt').read_text(encoding='utf-8'))

    def test_signed_candidates_keep_their_receipts_and_a_flat_folder_is_read(self):
        for platform in ('macos-arm64', 'macos-x86_64'):
            self.candidate(platform, signed=True, folder=self.candidates)
        before = (self.candidates / 'macos-arm64-candidate.json').read_text(encoding='utf-8')
        self.assertEqual(rehearsal.prepare(self.candidates, self.folder), (False, '1.6.0'))
        after = (self.folder / 'macos-arm64/macos-arm64-candidate.json').read_text(encoding='utf-8')
        self.assertEqual(json.loads(after), json.loads(before))

    def test_candidates_that_are_not_one_of_each_are_refused(self):
        self.candidate('macos-arm64')
        with self.assertRaisesRegex(ValueError, 'expected one macos-x86_64-candidate.json .* found 0'):
            rehearsal.prepare(self.candidates, self.folder)
        shutil.rmtree(self.folder)
        self.candidate('macos-x86_64')
        self.candidate('macos-x86_64', folder=self.candidates / 'again')
        with self.assertRaisesRegex(ValueError, 'found 2'):
            rehearsal.prepare(self.candidates, self.folder)
        shutil.rmtree(self.folder)
        shutil.rmtree(self.candidates / 'again')
        (self.candidates / 'candidate-macos-x86_64/Convolver-1.6.0-macos-x86_64.zip').unlink()
        with self.assertRaisesRegex(ValueError, 'lists Convolver-1.6.0-macos-x86_64.zip, which is not beside it'):
            rehearsal.prepare(self.candidates, self.folder)

    def test_the_verdict_allows_only_what_a_runner_cannot_pass(self):
        gatekeeper = ('check', 'A.gatekeeper.Convolver-1.6.0-macos-arm64.pkg', 'fail', 'Gatekeeper accepts it', '')
        render = ('check', 'D.render1', 'skip', 'Native REAPER render', 'Checker or REAPER unavailable')
        asked = ('answer', 'C1', 'skip', 'Installed without a warning?', '')
        problems, notes = rehearsal.judge(self.results(gatekeeper, render, asked), unsigned=True, reaper=False)
        self.assertEqual(problems, [])
        self.assertEqual(len([note for note in notes if note.startswith('allowed on this runner, ')]), 2)
        self.assertIn('1 questions were asked and skipped', notes[-1])
        # What is read from the Convolver log for a step answered ok is skipped with the step.
        for key in ('F1.rate', 'F2.rate', 'G1.version', 'G2.rate'):
            unread = ('check', key, 'skip', f'{key} (the Convolver log)', 'its step was not answered ok')
            problems, notes = rehearsal.judge(self.results(gatekeeper, render, unread), unsigned=True, reaper=False)
            self.assertEqual(problems, [], key)
            self.assertIn('every answer here is a skip', ' '.join(notes))
            failed = ('check', key, 'fail', f'{key} (the Convolver log)', '')
            problems, _ = rehearsal.judge(self.results(gatekeeper, render, failed), unsigned=True, reaper=False)
            self.assertEqual(problems, [f'{key} ({key} (the Convolver log)): fail'])
        # Signed candidates must pass Gatekeeper, and a runner with REAPER must render.
        problems, _ = rehearsal.judge(self.results(gatekeeper, render), unsigned=False, reaper=False)
        self.assertEqual(problems, ['A.gatekeeper.Convolver-1.6.0-macos-arm64.pkg (Gatekeeper accepts it): fail'])
        by_script = tuple(
            ('check', key, 'pass', f'REAPER by script: {key}', 'read')
            for key in ('B1', 'E1', 'H2', 'script.ready.project')
        )
        problems, _ = rehearsal.judge(self.results(render, *by_script), unsigned=True, reaper=True)
        self.assertEqual(problems, ['D.render1 (Native REAPER render): skip, Checker or REAPER unavailable'])
        problems, notes = rehearsal.judge(
            self.results(('check', 'D.render1', 'pass', 'Native REAPER render', ''), *by_script),
            unsigned=True,
            reaper=True,
        )
        self.assertEqual(problems, [])
        self.assertIn('4 findings by script in REAPER', notes[-1])
        # With REAPER, a part of the script that recorded nothing did not run.
        problems, _ = rehearsal.judge(self.results(*by_script[:2]), unsigned=True, reaper=True)
        self.assertEqual(
            problems,
            [
                'D.render1 was not checked: its part did not run',
                'script.ready.project was not checked: its part did not run',
                'H2 was not checked: its part did not run',
            ],
        )
        # Any other failure or skip, by whichever part, is a problem.
        for row, said in (
            (('check', 'window.gain.typed', 'fail', 'Window by script: window.gain.typed', 'still 0'), 'still 0'),
            (('check', 'H.restore', 'skip', 'Restore', 'No Rosetta'), 'H.restore (Restore): skip, No Rosetta'),
            (('check', 'D.render1', 'fail', 'Native REAPER render', ''), 'D.render1 (Native REAPER render): fail'),
        ):
            problems, _ = rehearsal.judge(self.results(row), unsigned=True, reaper=False)
            self.assertEqual(len(problems), 1, row)
            self.assertIn(said, problems[0])

    def test_the_verdict_needs_every_part_and_the_end_of_the_session(self):
        text = self.results()
        self.assertEqual(rehearsal.judge(text, unsigned=True, reaper=False)[0], [])
        without = text.replace('check\twindow.look\tpass\twindow.look\t\n', '')
        self.assertEqual(
            rehearsal.judge(without, unsigned=True, reaper=False)[0],
            ['window.look was not checked: its part did not run'],
        )
        problems, _ = rehearsal.judge(self.results(finished=False), unsigned=True, reaper=False)
        self.assertEqual(problems, ['the smoke test did not reach its end'])
        # A person's answer in a rehearsal means a stand-in did not stand in.
        problems, _ = rehearsal.judge(
            self.results(('answer', 'C1', 'ok', 'Installed?', '')), unsigned=True, reaper=False
        )
        self.assertEqual(problems, ['answers that no stand-in gave: C1'])
        # What evidence.py could not read is no rehearsal of it.
        for damaged in (text[:-3], text.replace('check\tJ.log\tpass', 'check\tJ.log\tperhaps')):
            problems, notes = rehearsal.judge(damaged, unsigned=True, reaper=False)
            self.assertEqual(len(problems), 1, damaged[-40:])
            self.assertTrue(problems[0].startswith('scripts/release/evidence.py cannot read the results: '))
            self.assertEqual(notes, [])
        # The smoke test empties its results before its first checks, and
        # every early stop after that leaves them empty.
        self.assertEqual(
            rehearsal.judge('', unsigned=True, reaper=False),
            (['the smoke test stopped before it recorded anything'], []),
        )

    def rehearse(self, *arguments, actions=True, **environment):
        """Runs the script as the workflow does, against the stand-in smoke test."""
        script = self.tmp / 'smoke.sh'
        executable(script, FAKE_SMOKE)
        tools = self.tmp / 'system'
        tools.mkdir(exist_ok=True)
        # The system's own tools, which the stand-ins come before or call.
        executable(tools / 'installer', '#!/bin/sh\necho "installer $*"\n')
        executable(tools / 'pkill', f'#!/bin/sh\necho "$*" >>"{self.tmp}/stopped.txt"\n')
        executable(tools / 'screencapture', f'#!/bin/sh\ntouch "{self.tmp}/a-real-picture"\n')
        # GitHub's list of releases, newest first: a draft, a preview, the
        # candidates' own version as the night after a release has it, and
        # the release before.
        (self.tmp / 'releases.json').write_text(json.dumps(self.releases), encoding='utf-8')
        executable(
            tools / 'gh',
            f'#!/bin/sh\necho "$*" >>"{self.tmp}/asked.txt"\n'
            f'[ -z "$FAKE_GH_FAILS" ] || exit 1\ncat "{self.tmp}/releases.json"\n',
        )
        env = dict(os.environ, PATH=f'{tools}{os.pathsep}{os.environ["PATH"]}', **environment)
        # Stands for the job's token, which the smoke test must not be given.
        env['GH_TOKEN'] = 'stand-in'  # noqa: S105
        env.pop('GITHUB_ACTIONS', None)
        if actions:
            env['GITHUB_ACTIONS'] = 'true'
        command = [sys.executable, str(ROOT / 'scripts/smoke/rehearsal.py'), str(self.candidates), str(self.folder)]
        return subprocess.run(
            [*command, '--script', str(script), *arguments], capture_output=True, text=True, env=env, check=False
        )

    def test_a_rehearsal_runs_the_smoke_test_behind_the_stand_ins(self):
        self.candidate('macos-arm64')
        self.candidate('macos-x86_64')
        done = self.rehearse('--previous', '1.4.99')
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn('candidates 1.6.0, unsigned, over 1.4.99, without REAPER', done.stdout)
        self.assertFalse((self.tmp / 'asked.txt').exists())
        self.assertIn(
            'allowed on this runner, Gatekeeper accepts only a signed and notarized package: A.gatekeeper.', done.stdout
        )
        self.assertIn('allowed on this runner, REAPER is not installed: D.render1', done.stdout)
        self.assertIn('The rehearsal passed', done.stdout)
        # The package was installed for this user by the stand-in, no picture
        # was taken, the question got its skip, and REAPER was stopped.
        pkg = self.folder.resolve() / 'macos-arm64/Convolver-1.6.0-macos-arm64.pkg'
        self.assertEqual(
            (self.folder / 'opened.txt').read_text(encoding='utf-8'),
            f'installer -pkg {pkg} -target CurrentUserHomeDirectory\n',
        )
        self.assertFalse((self.tmp / 'a-real-picture').exists())
        results = (self.folder / 'smoke-results.tsv').read_text(encoding='utf-8')
        self.assertIn('answer\tC1\tskip\t', results)
        self.assertIn('fact\tprevious\t1.4.99\n', results)
        # The token that lists the releases does not reach the smoke test or what it starts.
        self.assertEqual((self.folder / 'token.txt').read_text(encoding='utf-8'), 'token: none\n')
        self.assertEqual((self.tmp / 'stopped.txt').read_text(encoding='utf-8'), '-x REAPER\n')

    def test_the_release_before_is_never_the_version_under_test(self):
        # On the night after a release the latest published release is the
        # version main still builds, and the smoke test stops when PREVIOUS
        # is the version under test: the rehearsal gives it the one before.
        # A branch behind main is older than the latest release, and an
        # installer keeps a newer plug-in: again the newest release before.
        self.candidate('macos-arm64')
        self.candidate('macos-x86_64')
        done = self.rehearse()
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn('candidates 1.6.0, unsigned, over 1.5.0, ', done.stdout)
        self.assertIn('fact\tprevious\t1.5.0\n', (self.folder / 'smoke-results.tsv').read_text(encoding='utf-8'))
        self.assertEqual(
            (self.tmp / 'asked.txt').read_text(encoding='utf-8'), 'api repos/jrp2014/convolver/releases?per_page=30\n'
        )
        listed = self.releases
        self.assertEqual(rehearsal.previous_release('1.6.2', listed), '1.6.0')
        self.assertEqual(
            rehearsal.previous_release('1.6.0', [*listed[:3], {'tag_name': 'nightly'}, listed[4]]), '1.4.99'
        )
        self.assertEqual(rehearsal.previous_release('1.5.3', listed), '1.5.0')
        self.assertEqual(rehearsal.previous_release('1.10.0', [listed[4], listed[2], 'text', listed[3]]), '1.6.0')
        for version, given, message in (
            ('1.6.0', listed[:3], 'no published release older than 1.6.0'),
            ('1.4.99', listed, 'no published release older than 1.4.99'),
            ('1.6.0', {'message': 'Not Found'}, 'did not answer with a list'),
        ):
            with self.assertRaisesRegex(ValueError, message):
                rehearsal.previous_release(version, given)
        # A list that cannot be had stops the rehearsal before anything is installed.
        for failing in ({'FAKE_GH_FAILS': 'yes'}, {}):
            shutil.rmtree(self.folder)
            if not failing:
                self.releases = []
            done = self.rehearse(**failing)
            self.assertEqual(done.returncode, 2, failing)
            self.assertIn('cannot choose the release before 1.6.0: ', done.stderr)
            self.assertFalse((self.folder / 'opened.txt').exists())

    def test_with_reaper_its_parts_must_have_run(self):
        # The workflow says whether it installed REAPER; the machine is not
        # asked, so a Mac with REAPER runs these tests as any other does.
        self.candidate('macos-arm64')
        self.candidate('macos-x86_64')
        done = self.rehearse('--reaper', FAKE_SMOKE_REAPER='7.86')
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn('over 1.5.0, with REAPER.', done.stdout)
        self.assertIn('4 findings by script in REAPER', done.stdout)
        self.assertNotIn('REAPER is not installed', done.stdout)
        # REAPER was to be there and its parts recorded nothing, or a skip.
        shutil.rmtree(self.folder)
        done = self.rehearse('--reaper')
        self.assertEqual(done.returncode, 1)
        self.assertIn('::error::Smoke rehearsal: D.render1 (Native REAPER render): skip', done.stdout)
        for key in ('B1', 'E1', 'script.ready.project', 'H2'):
            self.assertIn(f'::error::Smoke rehearsal: {key} was not checked: its part did not run', done.stdout)

    def test_a_rehearsal_that_finds_a_problem_fails_and_shows_the_transcript(self):
        self.candidate('macos-arm64')
        self.candidate('macos-x86_64')
        done = self.rehearse(FAKE_SMOKE='window-fails')
        self.assertEqual(done.returncode, 1, done.stdout + done.stderr)
        self.assertIn(
            '::error::Smoke rehearsal: window.gain.typed (Window by script: window.gain.typed): fail, still 0',
            done.stdout,
        )
        self.assertIn('::error::Smoke rehearsal: window.look was not checked: its part did not run', done.stdout)
        self.assertIn('== the last lines of output.txt', done.stdout)
        shutil.rmtree(self.folder)
        done = self.rehearse(FAKE_SMOKE='stops')
        self.assertEqual(done.returncode, 1)
        self.assertIn('::error::Smoke rehearsal: the smoke test did not reach its end', done.stdout)
        self.assertIn('the smoke test ended with status 1', done.stdout)
        shutil.rmtree(self.folder)
        done = self.rehearse(FAKE_SMOKE='silent')
        self.assertEqual(done.returncode, 1)
        self.assertIn('::error::Smoke rehearsal: the smoke test wrote no smoke-results.tsv', done.stdout)
        self.assertIn('the smoke test ended with status 5', done.stdout)

    def test_a_rehearsal_refuses_a_persons_mac_and_a_folder_in_use(self):
        self.candidate('macos-arm64')
        self.candidate('macos-x86_64')
        done = self.rehearse(actions=False)
        self.assertEqual(done.returncode, 2)
        self.assertIn('on a GitHub Actions runner only', done.stderr)
        self.assertFalse(self.folder.exists())
        self.folder.mkdir()
        done = self.rehearse()
        self.assertEqual(done.returncode, 2)
        self.assertIn('exists: give a new folder', done.stderr)
        self.folder.rmdir()
        shutil.rmtree(self.candidates / 'candidate-macos-x86_64')
        done = self.rehearse()
        self.assertEqual(done.returncode, 2)
        self.assertIn('cannot prepare the candidates: expected one macos-x86_64-candidate.json', done.stderr)

    def test_a_smoke_test_that_never_ends_is_stopped(self):
        self.candidate('macos-arm64')
        self.candidate('macos-x86_64')
        rehearsal.prepare(self.candidates, self.folder)
        script = self.tmp / 'smoke.sh'
        executable(script, FAKE_SMOKE)
        # Nothing of the system's is reached: its installer has a stand-in too.
        tools = self.tmp / 'system'
        executable(tools / 'installer', '#!/bin/sh\necho "installer $*"\n')
        path = f'{tools}{os.pathsep}{os.environ["PATH"]}'
        with mock.patch.dict(os.environ, {'FAKE_SMOKE': 'hangs', 'PATH': path}):
            self.assertIsNone(rehearsal.run(script, self.folder.resolve(), '1.5.0', time_limit=3))
        results = (self.folder / 'smoke-results.tsv').read_text(encoding='utf-8')
        self.assertNotIn('finished', results)
        problems, _ = rehearsal.judge(results, unsigned=True, reaper=False)
        self.assertEqual(problems, ['the smoke test did not reach its end'])


# A stand-in for reaper_part.py under package_upgrade.py: it notes what it
# was started with and which Convolver is installed in the home folder it
# was given, and records each needed key as a pass. FAKE_UPGRADE names
# "PART:KEY:RESULT" to record instead (RESULT "none" leaves the key out),
# and FAKE_UPGRADE_STATUS the status of every part.
FAKE_UPGRADE_PART = r"""#!/usr/bin/env python3
import json, os, pathlib, sys
part = sys.argv[1]
given = dict(zip(sys.argv[2::2], sys.argv[3::2]))
home = pathlib.Path(os.environ['HOME'])
bundle = pathlib.Path(os.environ.get('FAKE_UPGRADE_BUNDLE') or home / '.vst3' / 'Convolver.vst3')
note = {
    'part': part, 'arguments': sys.argv[2:], 'home': str(home), 'log': os.environ.get('CONVOLVER_LOG'),
    'state': os.environ.get('XDG_STATE_HOME'), 'token': os.environ.get('GH_TOKEN'),
    'installed': sorted(path.name for path in bundle.iterdir()),
    'runs': os.access(bundle / 'run', os.X_OK),
    'package': (pathlib.Path(given['--package']) / 'VERSION.txt').read_text(encoding='utf-8').split()[1],
}
with open(os.environ['FAKE_UPGRADE_NOTES'], 'a', encoding='utf-8') as file:
    file.write(json.dumps(note) + '\n')
log = pathlib.Path(os.environ['CONVOLVER_LOG'])
log.parent.mkdir(parents=True, exist_ok=True)
with log.open('a', encoding='utf-8') as file:
    file.write(f'the plug-in in the part {part}\n')
folder = pathlib.Path(given['--folder'])
folder.mkdir(parents=True)
needed = {'previous': ['B1', 'B1.window', 'script.previous-version'],
          'upgrade': ['E1.version', 'E1', 'E1.window', 'E2', 'N.pair'],
          'window': ['script.window.shown', 'script.window.closed']}[part]
changed = dict(entry.split(':', 2)[1:] for entry in os.environ.get('FAKE_UPGRADE', '').split()
               if entry.startswith(part + ':'))
if part == 'previous' and changed.get('B1', 'pass') == 'pass':
    pathlib.Path(given['--project']).write_text('project', encoding='utf-8')
lines = ['script.sound\tinfo\tno sound device']
if 'script.reaper' in changed:
    lines, needed = [f'script.reaper\t{changed["script.reaper"]}\tREAPER did not start the script'], []
for key in needed:
    result = changed.get(key, 'pass')
    if result != 'none':
        lines.append(f'{key}\t{result}\tthe detail of {key}')
(folder / 'results.tsv').write_text('\n'.join(lines) + '\n', encoding='utf-8')
print(f'the part {part} was played', flush=True)
if os.environ.get('FAKE_UPGRADE_SLOW') == part:
    # As reaper_part.py does: a REAPER of its own, stopped when the part is asked to end.
    import signal, subprocess
    reaper = subprocess.Popen(['sleep', '60'])
    def asked(*_):
        reaper.kill()
        reaper.wait()
        with open(os.environ['FAKE_UPGRADE_NOTES'], 'a', encoding='utf-8') as file:
            file.write(f'stopped its REAPER {reaper.pid}\n')
        sys.exit(1)
    signal.signal(signal.SIGTERM, asked)
    signal.pause()
sys.exit(int(os.environ.get('FAKE_UPGRADE_STATUS', '0')))
"""

# Stand-ins for gh, which lists the published releases, and for curl, which
# copies the ZIP that FAKE_DOWNLOADS holds under the address's last part.
FAKE_UPGRADE_GH = r"""#!/usr/bin/env python3
import os, sys
open(os.environ['FAKE_UPGRADE_NOTES'], 'a', encoding='utf-8').write('gh ' + ' '.join(sys.argv[1:]) + '\n')
print(os.environ['FAKE_RELEASES'])
"""
FAKE_UPGRADE_CURL = r"""#!/usr/bin/env python3
import os, shutil, sys
open(os.environ['FAKE_UPGRADE_NOTES'], 'a', encoding='utf-8').write('curl ' + sys.argv[-1] + '\n')
source = os.path.join(os.environ['FAKE_DOWNLOADS'], sys.argv[-1].rsplit('/', 1)[1])
if not os.path.exists(source):
    sys.exit('curl: (22) The requested URL returned error: 404')
shutil.copy(source, sys.argv[sys.argv.index('-o') + 1])
"""


@unittest.skipUnless(shutil.which('unzip'), 'the script unpacks with unzip, as the install guide says')
class PackageUpgrade(unittest.TestCase):
    """scripts/smoke/package_upgrade.py: the Linux package's upgrade in
    REAPER, with a stand-in for the part REAPER plays."""

    def setUp(self):
        self.tmp = pathlib.Path(self.enterContext(tempfile.TemporaryDirectory(prefix=RATES_IN_A_NAME)))
        self.folder = self.tmp / 'run'
        self.notes = self.tmp / 'notes.txt'
        self.reaper = executable(self.tmp / 'reaper', '#!/bin/sh\n')
        self.candidate = self.package('1.6.0')
        self.previous = self.package('1.5.0', only_in_this='left-from-1.5.0')
        environment = {'FAKE_UPGRADE_NOTES': str(self.notes), 'DISPLAY': ':99', 'XDG_STATE_HOME': '/elsewhere'}
        environment['GH_TOKEN'] = 'stand-in'  # noqa: S105
        patches = [
            mock.patch.object(package_upgrade, 'REAPER_PART', executable(self.tmp / 'part.py', FAKE_UPGRADE_PART)),
            mock.patch.object(package_upgrade.sys, 'platform', 'linux'),
            mock.patch.dict(os.environ, environment),
        ]
        for patch in patches:
            patch.start()
            self.addCleanup(patch.stop)
        os.environ.pop('GITHUB_ACTIONS', None)
        os.environ.pop('FAKE_UPGRADE', None)

    def package(self, version, *, only_in_this='', first_line=None, folder=None):
        """A Linux ZIP of `version`: VERSION.txt and a bundle that holds a
        program and a file named for the version."""
        archive = (folder or self.tmp) / f'Convolver-{version}-linux-x86_64.zip'
        archive.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(archive, 'w') as file:
            file.writestr('VERSION.txt', f'{first_line or f"Convolver {version}"}\nRelease.\n')
            file.writestr(f'VST3/Convolver.vst3/of-{version}', version)
            program = zipfile.ZipInfo('VST3/Convolver.vst3/run')
            program.external_attr = 0o755 << 16
            file.writestr(program, '#!/bin/sh\n')
            if only_in_this:
                file.writestr(f'VST3/Convolver.vst3/{only_in_this}', 'x')
        return archive

    def play_upgrade(self, *arguments, previous=True, **environment):
        words = [str(self.candidate), str(self.folder), '--reaper', str(self.reaper), *arguments]
        if previous:
            words += ['--previous-package', str(self.previous)]
        output = io.StringIO()
        redirected = (contextlib.redirect_stdout(output), contextlib.redirect_stderr(output))
        with redirected[0], redirected[1], mock.patch.dict(os.environ, environment):
            try:
                status = package_upgrade.main(words)
            except SystemExit as stopped:
                status = stopped.code
        return status, output.getvalue()

    def parts(self):
        lines = self.notes.read_text(encoding='utf-8').splitlines() if self.notes.exists() else []
        return [json.loads(line) for line in lines if line.startswith('{')]

    def test_the_published_release_then_the_package_in_its_place_then_its_window(self):
        status, said = self.play_upgrade()
        self.assertEqual(status, 0, said)
        self.assertIn('The upgrade from Convolver 1.5.0 to 1.6.0 (Release.) in REAPER', said)
        self.assertIn('The upgrade in REAPER passed', said)
        previous, upgrade, window = self.parts()
        self.assertEqual([note['part'] for note in (previous, upgrade, window)], ['previous', 'upgrade', 'window'])
        # Each part met the Convolver that the install guide's steps had put there,
        # with nothing of the older copy left inside the bundle, and its programs still programs.
        self.assertEqual(previous['installed'], ['left-from-1.5.0', 'of-1.5.0', 'run'])
        self.assertEqual(upgrade['installed'], ['of-1.6.0', 'run'])
        self.assertEqual(window['installed'], ['of-1.6.0', 'run'])
        self.assertTrue(previous['runs'] and upgrade['runs'])
        # A home folder of the run's own, with the plug-in's log where Linux keeps it.
        home = self.folder.resolve() / 'home'
        for note in (previous, upgrade, window):
            self.assertEqual(note['home'], str(home))
            self.assertEqual(note['log'], str(home / '.local/state/convolver/convolver.log'))
            self.assertIsNone(note['state'])
            # What lets the run ask GitHub for the releases goes no further.
            self.assertIsNone(note['token'])
            # The package under test gives the tools and the examples for every part.
            self.assertEqual(note['package'], '1.6.0')
        versions = [note['arguments'][note['arguments'].index('--version') + 1] for note in (previous, upgrade)]
        self.assertEqual(versions, ['1.5.0', '1.6.0'])
        self.assertIn('linux_audio_mode=2', previous['arguments'])
        self.assertNotIn('--project', window['arguments'])
        project = previous['arguments'][previous['arguments'].index('--project') + 1]
        self.assertEqual(project, str(self.folder.resolve() / 'saved-with-1.5.0.rpp'))
        results = (self.folder / 'results.tsv').read_text(encoding='utf-8').splitlines()
        self.assertIn('previous\tB1\tpass\tthe detail of B1', results)
        self.assertIn('upgrade\tN.pair\tpass\tthe detail of N.pair', results)
        self.assertIn('window\tscript.window.closed\tpass\tthe detail of script.window.closed', results)
        self.assertIn('the part window was played', (self.folder / 'window-output.txt').read_text(encoding='utf-8'))
        self.assertEqual(
            (self.folder / 'convolver-log.txt').read_text(encoding='utf-8').splitlines(),
            [f'the plug-in in the part {part}' for part in ('previous', 'upgrade', 'window')],
        )

    def test_a_finding_that_failed_was_skipped_or_is_missing_is_a_problem(self):
        for number, (changed, problem) in enumerate(
            (
                ('upgrade:E1:fail', 'upgrade: E1 failed: the detail of E1'),
                ('upgrade:N.pair:skip', 'upgrade: N.pair was skipped: the detail of N.pair'),
                ('window:script.window.closed:none', 'window: script.window.closed was not answered'),
                (
                    'upgrade:script.reaper:skip',
                    'upgrade: E1.version was not answered (script.reaper was skipped: REAPER did not start the script)',
                ),
            )
        ):
            self.folder = self.tmp / f'run-{number}'
            status, said = self.play_upgrade(FAKE_UPGRADE=changed)
            self.assertEqual(status, 1, said)
            self.assertIn(problem, said)
            self.assertNotIn('passed', said)
        # A part that ends with a status of its own is one too, whatever it recorded.
        self.folder = self.tmp / 'run-status'
        status, said = self.play_upgrade(FAKE_UPGRADE_STATUS='130')
        self.assertEqual(status, 1)
        self.assertIn('previous: reaper_part.py ended with status 130', said)

    def test_without_the_published_releases_project_the_package_is_not_played(self):
        status, said = self.play_upgrade(FAKE_UPGRADE='previous:B1:fail', GITHUB_ACTIONS='true')
        self.assertEqual(status, 1)
        self.assertEqual([note['part'] for note in self.parts()], ['previous'])
        self.assertIn('::error::Linux package in REAPER: previous: B1 failed', said)
        self.assertIn('the package: not played', said)

    def test_a_part_out_of_time_is_asked_to_stop_and_takes_its_reaper_with_it(self):
        limits = (
            mock.patch.object(package_upgrade, 'PART_LIMIT', 2),
            mock.patch.object(package_upgrade, 'STOP_LIMIT', 20),
        )
        with limits[0], limits[1]:
            status, said = self.play_upgrade(FAKE_UPGRADE_SLOW='previous')
        self.assertEqual(status, 1, said)
        self.assertIn('the part previous was played', said)
        self.assertIn('did not finish within 2 s and was stopped', said)
        self.assertIn('previous: reaper_part.py ended with status 124', said)
        self.assertIn('the package: not played', said)
        stopped = [line for line in self.notes.read_text(encoding='utf-8').splitlines() if line.startswith('stopped')]
        self.assertEqual(len(stopped), 1, stopped)
        with self.assertRaises(ProcessLookupError):
            os.kill(int(stopped[0].split()[-1]), 0)
        self.assertEqual([entry['part'] for entry in self.parts()], ['previous'])

    def test_what_stops_the_run_before_it_starts(self):
        self.folder.mkdir()
        status, said = self.play_upgrade()
        self.assertEqual(status, 2)
        self.assertIn('exists already', said)
        self.folder = self.tmp / 'no-display'
        status, said = self.play_upgrade(DISPLAY='')
        self.assertEqual(status, 2)
        self.assertIn('xvfb-run', said)
        self.assertFalse(self.folder.exists())
        status, said = self.play_upgrade('--previous', '1.4.99')
        self.assertEqual(status, 2)
        self.assertIn('is Convolver 1.5.0, not the 1.4.99 asked for', said)
        # An upgrade is from an older release: the version each part reads
        # could not tell the package from itself.
        for name, older in (('itself', self.candidate), ('newer', self.package('1.6.2', folder=self.tmp / 'newer'))):
            self.folder, self.previous = self.tmp / f'from-{name}', older
            status, said = self.play_upgrade()
            self.assertEqual(status, 2, said)
            self.assertIn('which is not older than the package, 1.6.0', said)
        self.candidate = self.package('1.6.1', first_line='Convolver preview')
        self.folder = self.tmp / 'no-version'
        status, said = self.play_upgrade()
        self.assertEqual(status, 2)
        self.assertIn('not "Convolver X.Y.Z"', said)
        self.candidate = self.tmp / 'empty'
        self.candidate.mkdir()
        self.folder = self.tmp / 'no-package'
        status, said = self.play_upgrade()
        self.assertEqual(status, 2)
        self.assertIn('holds 0 files named Convolver-*-linux-x86_64.zip', said)
        self.assertEqual(self.parts(), [])

    def test_the_package_is_found_in_a_ci_runs_folder_and_the_release_before_it_is_fetched(self):
        run = self.tmp / 'candidate-linux-x86_64'
        self.candidate = self.package('1.6.0', folder=run).parent
        (run / 'linux-x86_64-candidate.json').write_text('{}', encoding='utf-8')
        tools = self.tmp / 'tools'
        executable(tools / 'gh', FAKE_UPGRADE_GH)
        executable(tools / 'curl', FAKE_UPGRADE_CURL)
        releases = [
            {'tag_name': 'v1.6.0', 'draft': False, 'prerelease': False},
            {'tag_name': 'v1.5.0', 'draft': False, 'prerelease': False},
            {'tag_name': 'v1.4.99', 'draft': False, 'prerelease': False},
        ]
        environment = {
            'PATH': f'{tools}{os.pathsep}{os.environ["PATH"]}',
            'FAKE_RELEASES': json.dumps(releases),
            'FAKE_DOWNLOADS': str(self.tmp),
        }
        status, said = self.play_upgrade(previous=False, **environment)
        self.assertEqual(status, 0, said)
        asked = [line for line in self.notes.read_text(encoding='utf-8').splitlines() if not line.startswith('{')]
        self.assertEqual(
            asked,
            [
                'gh api repos/jrp2014/convolver/releases?per_page=30',
                'curl https://github.com/jrp2014/convolver/releases/download/v1.5.0/Convolver-1.5.0-linux-x86_64.zip',
            ],
        )
        # A release that GitHub does not have ends the run before REAPER starts.
        self.folder = self.tmp / 'no-release'
        self.notes.unlink()
        status, said = self.play_upgrade('--previous', '1.4.98', previous=False, **environment)
        self.assertEqual(status, 2)
        self.assertIn('curl could not fetch', said)
        self.assertEqual(self.parts(), [])


# A stand-in for a Convolver installer for Windows: run with /S it puts a
# bundle named for its version where the installers do, in place of the one
# there, as an upgrade does. FAKE_SETUP names "VERSION:fails" or
# "VERSION:nothing" for an installer that ends badly or installs nothing.
FAKE_SETUP = r"""#!/usr/bin/env python3
import os, pathlib, re, shutil, sys
version = re.search(r'Convolver-([0-9.]+)-windows', sys.argv[0]).group(1)
wish = dict(entry.split(':') for entry in os.environ.get('FAKE_SETUP', '').split()).get(version)
open(os.environ['FAKE_UPGRADE_NOTES'], 'a', encoding='utf-8').write(f'setup {version} {" ".join(sys.argv[1:])}\n')
if wish == 'fails':
    sys.exit('a plug-in host has Convolver open')
bundle = pathlib.Path(os.environ['COMMONPROGRAMW6432']) / 'VST3' / 'Convolver.vst3'
shutil.rmtree(bundle, ignore_errors=True)
if wish != 'nothing':
    bundle.mkdir(parents=True)
    (bundle / f'of-{version}').write_text(version, encoding='utf-8')
    (bundle / 'run').write_text('#!/bin/sh\n', encoding='utf-8')
    (bundle / 'run').chmod(0o755)
"""


class PackageUpgradeOnWindows(unittest.TestCase):
    """scripts/smoke/package_upgrade.py for the Windows package: the
    installers run silently, with stand-ins for them and for the part
    REAPER plays."""

    def setUp(self):
        self.tmp = pathlib.Path(self.enterContext(tempfile.TemporaryDirectory(prefix=RATES_IN_A_NAME)))
        self.folder = self.tmp / 'run'
        self.notes = self.tmp / 'notes.txt'
        self.reaper = executable(self.tmp / 'reaper.exe', '#!/bin/sh\n')
        self.common = self.tmp / 'Common Files'
        self.candidate = self.tmp / 'candidate-windows-x86_64'
        self.package('1.6.0', self.candidate)
        self.previous = self.setup('1.5.0', self.tmp)
        environment = {
            'FAKE_UPGRADE_NOTES': str(self.notes),
            'FAKE_UPGRADE_BUNDLE': str(self.common / 'VST3' / 'Convolver.vst3'),
            'COMMONPROGRAMW6432': str(self.common),
            'GITHUB_ACTIONS': 'true',
        }
        environment['GH_TOKEN'] = 'stand-in'  # noqa: S105
        patches = [
            mock.patch.object(package_upgrade, 'REAPER_PART', executable(self.tmp / 'part.py', FAKE_UPGRADE_PART)),
            mock.patch.object(package_upgrade.sys, 'platform', 'win32'),
            mock.patch.dict(os.environ, environment),
        ]
        for patch in patches:
            patch.start()
            self.addCleanup(patch.stop)
        os.environ.pop('FAKE_UPGRADE', None)
        os.environ.pop('FAKE_SETUP', None)

    def setup(self, version, folder, name='-unsigned-setup.exe'):
        return executable(folder / f'Convolver-{version}-windows-x86_64{name}', FAKE_SETUP)

    def package(self, version, folder, setup_version=None):
        folder.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(folder / f'Convolver-{version}-windows-x86_64.zip', 'w') as file:
            file.writestr('VERSION.txt', f'Convolver {version}\nRelease.\n')
            file.writestr(f'VST3/Convolver.vst3/of-{version}', version)
        self.setup(setup_version or version, folder)

    def play_upgrade(self, *arguments, previous=True, **environment):
        words = [str(self.candidate), str(self.folder), '--reaper', str(self.reaper), *arguments]
        if previous:
            words += ['--previous-package', str(self.previous)]
        output = io.StringIO()
        redirected = (contextlib.redirect_stdout(output), contextlib.redirect_stderr(output))
        with redirected[0], redirected[1], mock.patch.dict(os.environ, environment):
            try:
                status = package_upgrade.main(words)
            except SystemExit as stopped:
                status = stopped.code
        return status, output.getvalue()

    def noted(self):
        lines = self.notes.read_text(encoding='utf-8').splitlines() if self.notes.exists() else []
        return [json.loads(line) if line.startswith('{') else line for line in lines]

    def test_each_installer_runs_silently_before_its_part_and_no_window_part_follows(self):
        status, said = self.play_upgrade()
        self.assertEqual(status, 0, said)
        self.assertIn('The upgrade from Convolver 1.5.0 to 1.6.0 (Release.) in REAPER', said)
        setup_old, previous, setup_new, upgrade = self.noted()
        self.assertEqual((setup_old, setup_new), ('setup 1.5.0 /S', 'setup 1.6.0 /S'))
        self.assertEqual((previous['part'], upgrade['part']), ('previous', 'upgrade'))
        self.assertEqual((previous['installed'], upgrade['installed']), (['of-1.5.0', 'run'], ['of-1.6.0', 'run']))
        log = str(self.folder.resolve() / 'convolver-log.txt')
        for note in (previous, upgrade):
            self.assertEqual(note['log'], log)
            self.assertIsNone(note['token'])
            self.assertEqual(note['package'], '1.6.0')
            # REAPER's dummy sound device, in a section of its own after the other settings.
            settings = [
                note['arguments'][at + 1] for at, word in enumerate(note['arguments']) if word == '--reaper-setting'
            ]
            self.assertEqual(settings, ['[audioconfig]', 'mode=4', 'dummy_srate=48000', 'dummy_blocksize=512'])
        self.assertEqual(
            (self.folder / 'convolver-log.txt').read_text(encoding='utf-8').splitlines(),
            ['the plug-in in the part previous', 'the plug-in in the part upgrade'],
        )
        results = (self.folder / 'results.tsv').read_text(encoding='utf-8')
        self.assertIn('upgrade\tN.pair\tpass', results)
        self.assertNotIn('script.window', results)

    def test_a_part_out_of_time_is_ended_with_all_it_started(self):
        # Windows has no request to stop that a program without a window
        # hears, so the part and everything it started are ended at once.
        process = subprocess.Popen(['sleep', '60'], stdout=subprocess.PIPE)
        self.addCleanup(process.wait)
        self.addCleanup(process.kill)
        asked = []

        def taskkill(words, **_):
            asked.append(words)
            process.kill()
            return subprocess.CompletedProcess(words, 0)

        on_windows = mock.patch.object(package_upgrade, 'WINDOWS', new=True)
        with on_windows, mock.patch.object(package_upgrade.subprocess, 'run', taskkill):
            self.assertEqual(package_upgrade.stop(process), b'')
        self.assertEqual(asked, [['taskkill', '/T', '/F', '/PID', str(process.pid)]])
        self.assertIsNotNone(process.poll())

    def test_it_installs_for_everyone_so_it_runs_on_a_ci_machine_only(self):
        status, said = self.play_upgrade(GITHUB_ACTIONS='')
        self.assertEqual(status, 2)
        self.assertIn('on a GitHub Actions machine only', said)
        self.assertFalse(self.folder.exists())
        self.assertEqual(self.noted(), [])

    def test_an_installer_that_fails_or_installs_nothing_is_a_problem(self):
        status, said = self.play_upgrade(FAKE_SETUP='1.6.0:fails')
        self.assertEqual(status, 1, said)
        self.assertIn('upgrade: Convolver 1.6.0 could not be installed: Convolver-1.6.0-windows-x86_64', said)
        self.assertIn('a plug-in host has Convolver open', said)
        # The published release was played, and the package was not.
        self.assertEqual([note['part'] for note in self.noted() if isinstance(note, dict)], ['previous'])
        self.folder = self.tmp / 'nothing'
        status, said = self.play_upgrade(FAKE_SETUP='1.5.0:nothing')
        self.assertEqual(status, 1, said)
        self.assertIn('previous: Convolver 1.5.0 could not be installed', said)
        self.assertIn('ended well and left no', said)

    def test_the_package_needs_its_own_installer_and_a_folder(self):
        other = self.tmp / 'other'
        self.package('1.6.0', other, setup_version='1.6.1')
        self.candidate = other
        status, said = self.play_upgrade()
        self.assertEqual(status, 2)
        self.assertIn('is not the installer of Convolver 1.6.0', said)
        self.candidate = self.tmp / 'candidate-windows-x86_64' / 'Convolver-1.6.0-windows-x86_64.zip'
        self.folder = self.tmp / 'zip-alone'
        status, said = self.play_upgrade()
        self.assertEqual(status, 2)
        self.assertIn('holds 0 files named Convolver-*-windows-x86_64.zip', said)
        self.assertEqual(self.noted(), [])

    def test_the_release_before_is_fetched_as_its_installer(self):
        tools = self.tmp / 'tools'
        executable(tools / 'gh', FAKE_UPGRADE_GH)
        executable(tools / 'curl', FAKE_UPGRADE_CURL)
        releases = [
            {'tag_name': 'v1.6.0', 'draft': False, 'prerelease': False},
            {'tag_name': 'v1.5.0', 'draft': False, 'prerelease': False},
        ]
        environment = {
            'PATH': f'{tools}{os.pathsep}{os.environ["PATH"]}',
            'FAKE_RELEASES': json.dumps(releases),
            'FAKE_DOWNLOADS': str(self.tmp),
        }
        status, said = self.play_upgrade(previous=False, **environment)
        self.assertEqual(status, 0, said)
        self.assertEqual(
            self.noted()[:3],
            [
                'gh api repos/jrp2014/convolver/releases?per_page=30',
                (
                    'curl https://github.com/jrp2014/convolver/releases/download/v1.5.0/'
                    'Convolver-1.5.0-windows-x86_64-unsigned-setup.exe'
                ),
                'setup 1.5.0 /S',
            ],
        )


if __name__ == '__main__':
    unittest.main()
