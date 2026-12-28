#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for scripts/smoke/trial.py (HOST-31) without REAPER or a Mac.

The trial runs once on jrp's Mac, so these check anywhere what can be: the
WAV reading, the command exchange with scripts/reaper/serve.lua, and a whole
run against stand-ins for REAPER, the command-line tool, the window tool,
the Audio Unit host and macOS's screencapture.
"""

import importlib.util
import os
import pathlib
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

# A stand-in REAPER for serve.lua's commands: reads CONFIG from the script it
# is given, answers "ready" and then each command as REAPER would. A render
# is silent when the preset's name carries another rate than the render's
# (at 44.1 kHz once the stand-in window tool has chosen a list), unless the
# effect is switched off. Given -cfgfile, it lists the plug-ins in the
# folder that reaper.ini names in a cache beside it, as REAPER does (and one
# more with FAKE_REAPER_SCANS=more). FAKE_REAPER=exit quits before
# answering, FAKE_REAPER=slow takes a minute to and FAKE_REAPER=asks waits
# until the stand-in window tool has answered its question; FAKE_REAPER_HANGS
# and FAKE_REAPER_DIES name a command at which it stops answering or exits.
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
    while os.environ.get('FAKE_REAPER') == 'asks' and not os.path.exists(os.environ['FAKE_COUNTER'] + '.answered'):
        time.sleep(0.05)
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
            if os.path.exists(os.environ.get('FAKE_COUNTER', '') + '.list'):
                silent = enabled and rate == '44100'  # A list for 48 and 96 kHz was chosen in the window.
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
        elif verb in ('new', 'mute', 'show', 'play', 'undo', 'redo'):
            answer(number, 'ok', '1')
        else:
            answer(number, 'error', 'no command named ' + verb)
    """
).lstrip()

# A stand-in convolver: --compare says the files match when both are silent
# or neither is, and --filter writes the input as the output.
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
# last, up to FAKE_WINDOWS (2: the host's own and the one it then shows; the
# stand-in Audio Unit host has the second only), at
# the level REAPER floats a plug-in's window on a Mac (1, or FAKE_LEVEL), and
# a dialog from Choose Filter until a path is typed (with FAKE_WINDOWS=99 it
# stays open, with FAKE_NO_DIALOG none opens, and FAKE_ACCESSIBILITY=no is a
# missing permission); the tree names the
# list, and the Gain box takes what is typed: Return sets it, where the
# stand-in REAPER reads it, and Escape drops it. With FAKE_NOT_IN_FRONT
# (all, or one command's name) the commands that press keys press none and
# exit 4, as the tool does when another program is in front. A path that
# holds FAKE_PAUSE_AT is noted in FAKE_COUNTER.paused and then takes a
# minute to type. A path typed joins the list in FAKE_RECENT, as a filter
# chosen in Convolver's window joins Recent Filters. "answer" finds no
# question (exit 3), but for one with FAKE_REAPER=asks, whose answer it
# notes in FAKE_COUNTER.answered. "sound" names one output device at the
# rate in FAKE_COUNTER.rate (44100 without it), which "sound-rate" sets.
FAKE_WINDOW_TOOL = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import os, sys
    command = sys.argv[1]
    if command in ('focus', 'type', 'key', 'path') and os.environ.get('FAKE_NOT_IN_FRONT') in ('all', command):
        print('process 1 is not in front (Other has the keys): no key was pressed')
        sys.exit(4)
    if command == 'permissions':
        allowed = os.environ.get('FAKE_ACCESSIBILITY', 'yes')
        print('screen=yes accessibility=' + allowed)
        sys.exit(0 if allowed == 'yes' else 1)
    elif command == 'windows':
        counter = os.environ['FAKE_COUNTER']
        count = int(open(counter).read()) + 1 if os.path.exists(counter) else 1
        count = min(count, int(os.environ.get('FAKE_WINDOWS', '2')))
        open(counter, 'w').write(str(count))
        for number in range(1, count + 1):
            shown = 'hidden' if number < count and os.path.exists(counter + '.au') else 'on-screen'
            print(f'{number}\\t{os.environ.get("FAKE_LEVEL", "1")}\\t{shown}\\t0,0,{600 + number},400\\tConvolver')
        if os.path.exists(counter + '.dialog'):
            print('900\\t0\\ton-screen\\t0,0,500,300\\tOpen')
    elif command == 'choose' and sys.argv[3] == 'Choose Filter':
        if 'FAKE_NO_DIALOG' not in os.environ:
            open(os.environ['FAKE_COUNTER'] + '.dialog', 'w').write('open')
        print('chose Choose File')
    elif command == 'tree':
        print('\\n'.join(['AXWindow title="Convolver"'] + ['  AXStaticText value="echo-48k-repeat-96k.txt"'] * 6))
    elif command == 'path':
        if 'FAKE_RECENT' in os.environ:
            open(os.environ['FAKE_RECENT'], 'a').write(sys.argv[3] + '\\n')
        if os.environ.get('FAKE_PAUSE_AT', 'no pause') in sys.argv[3]:
            import time
            open(os.environ['FAKE_COUNTER'] + '.paused', 'w').write(sys.argv[3])
            time.sleep(60)
        open(os.environ['FAKE_COUNTER'] + '.list', 'w').write(sys.argv[3])
        if os.environ.get('FAKE_WINDOWS', '2') == '2':
            os.remove(os.environ['FAKE_COUNTER'] + '.dialog')
    elif command == 'type':
        open(os.environ['FAKE_COUNTER'] + '.typed', 'w').write(sys.argv[3])
    elif command == 'key':
        typed = os.environ['FAKE_COUNTER'] + '.typed'
        if os.path.exists(typed):
            if sys.argv[3] == 'return':
                open(os.environ['FAKE_COUNTER'] + '.gain', 'w').write(open(typed).read() + '.0')
            os.remove(typed)
    elif command == 'answer':
        answered = os.environ['FAKE_COUNTER'] + '.answered'
        if os.environ.get('FAKE_REAPER') != 'asks' or os.path.exists(answered):
            sys.exit(3)
        open(answered, 'w').write(sys.argv[3] + ': ' + sys.argv[4])
        print(f'answered "{sys.argv[3]}" with AXButton title="{sys.argv[4]}": 0')
    elif command in ('sound', 'sound-rate'):
        rate = os.environ['FAKE_COUNTER'] + '.rate'
        was = open(rate).read() if os.path.exists(rate) else '44100'
        if command == 'sound':
            print(f'output\\t73\\t{was}\\tSpeakers\\t44100,48000,96000')
        else:
            open(rate, 'w').write(sys.argv[3])
            print(f'device {sys.argv[2]}: was {was} Hz, now {sys.argv[3]} Hz (status 0)')
    elif command == 'value':
        for name in ('.typed', '.gain'):
            if os.path.exists(os.environ['FAKE_COUNTER'] + name):
                print(open(os.environ['FAKE_COUNTER'] + name).read())
                break
        else:
            print('0.0')
    else:
        print(command, 'done')
    """
).lstrip()

FAKE_AU_HOST = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import os, time
    open(os.environ['FAKE_COUNTER'] + '.au', 'w').write('started')
    print('READY pid=' + str(os.getpid()), flush=True)
    time.sleep(60)  # fake-au-host
    """
).lstrip()

# Stand-ins for what smoke_trial.sh runs: curl copies a fetched script from
# this checkout (and refuses another commit) or the package ZIP of the test,
# and xcrun "compiles" a Swift tool into the stand-in of that name.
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
    assert sys.argv[1:4] == ['swiftc', '-O', '-o'], sys.argv
    name = os.path.basename(sys.argv[5]).replace('.swift', '')
    shutil.copyfile(os.path.join(os.environ['FAKE_TOOLS'], name), sys.argv[4])
    os.chmod(sys.argv[4], 0o755)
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
                'smoke/au_host.swift',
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
        self.directory = tempfile.TemporaryDirectory()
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
        executable(base / 'tools' / 'au_host', FAKE_AU_HOST)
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

    def test_a_missing_permission_stops_it_before_reaper_starts(self):
        result = self.run_script(FAKE_ACCESSIBILITY='no')
        self.assertEqual(result.returncode, 3, result.stdout + result.stderr)
        self.assertIn('screen=yes accessibility=no', result.stdout)
        self.assertIn(
            'Then run the same command again (with a folder named, name another). Nothing was run.', result.stdout
        )
        self.assertFalse((self.base / 'out' / 'results').exists())
        self.assertFalse((self.base / 'out' / 'trial-results.zip').exists())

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
        self.directory = tempfile.TemporaryDirectory()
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
        self.directory = tempfile.TemporaryDirectory()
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
        _, _ = trial.private_profile(self.base / 'more', ('linux_audio_mode=2',))
        more = (self.base / 'more' / 'reaper-profile' / 'reaper.ini').read_text(encoding='utf-8')
        self.assertTrue(more.startswith('[REAPER]\n'))
        self.assertTrue(more.endswith('\nverchk=0\nlinux_audio_mode=2\n'))
        session = trial.Session(str(self.reaper), self.base / 'out', profile=ini)
        self.assertTrue(session.close())
        cache = (ini.parent / 'reaper-vstplugins64.ini').read_text(encoding='utf-8')
        self.assertIn('Convolver.vst3=', cache)
        self.assertNotIn('Other', cache)


class Run(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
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
        self.assertEqual(results['au'][0], 'skip')
        self.assertIn('REAPER added no Undo step', results['undo.script-gain'][1])
        self.assertEqual((self.base / 'out' / 'convolver-log.txt').read_text(encoding='utf-8'), '')

    def test_the_whole_run_with_the_mac_tools(self):
        (self.base / 'Downloads').mkdir()
        status, results = self.run_trial(
            '--reaper',
            str(self.reaper),
            '--window-tool',
            str(executable(self.base / 'window_tool', FAKE_WINDOW_TOOL)),
            '--au-tool',
            str(executable(self.base / 'au_host', FAKE_AU_HOST)),
        )
        self.assertEqual(status, 0)
        self.assertEqual([key for key in results if key.endswith('.stopped')], [])
        for key in (
            'window.found',
            'window.picture.opened',
            'window.tree.opened',
            'window.show.Details',
            'window.keys.return-sets',
            'window.keys.escape-restores',
            'window.size.large',
            'window.list.choose.menu',
            'window.list.choose.path',
            'list.loaded',
            'list.48000',
            'au.window-opened',
            'au.picture.opened',
            'au.installed.path',
            'au.downloads.path',
            'au.keys.return-sets',
            'reaper.quit',
        ):
            self.assertEqual(results[key][0], 'pass', (key, results[key][1]))
        self.assertEqual(results['window.list.choose.dialog-closed'][0], 'pass')
        self.assertTrue((self.base / 'out' / 'pictures' / 'window-opened.png').exists())
        self.assertTrue((self.base / 'out' / 'trees' / 'au-installed.txt').exists())
        self.assertEqual(list((self.base / 'Downloads').iterdir()), [])
        self.assertEqual(results['reaper.profile'][0], 'pass', results['reaper.profile'][1])
        # File dialogs can show other folders: no picture of one without --all-pictures.
        self.assertEqual([path.name for path in (self.base / 'out' / 'pictures').glob('*dialog*')], [])

    def test_a_dialog_that_stays_open_ends_reaper_unasked(self):
        with mock.patch.dict(os.environ, {'FAKE_WINDOWS': '99'}):
            status, results = self.run_trial(
                '--reaper',
                str(self.reaper),
                '--window-tool',
                str(executable(self.base / 'window_tool', FAKE_WINDOW_TOOL)),
                '--all-pictures',
            )
        self.assertEqual(status, 0)
        self.assertEqual(results['window.list.choose.dialog-closed'][0], 'fail')
        self.assertEqual(results['reaper.stopped'][0], 'fail')
        self.assertIn('a window stayed open after the path was typed', results['reaper.stopped'][1])
        self.assertIn('without being asked to save', results['reaper.stopped'][1])
        self.assertNotIn('list.loaded', results)
        self.assertNotIn('reaper.quit', results)
        self.assertFalse((self.base / 'out' / 'serve-at-quit.rpp').exists())
        self.assertFalse(self.trial_reaper_runs())
        self.assertTrue((self.base / 'out' / 'pictures' / 'window-list.choose-left-open-1.png').exists())

    def test_no_picture_or_tree_is_taken_while_the_host_shows_an_alert(self):
        with mock.patch.dict(os.environ, {'FAKE_LEVEL': '8'}):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools()[:2])
        self.assertEqual(status, 0)
        for key in ('window.picture.opened', 'window.tree.opened'):
            self.assertEqual(results[key][0], 'fail')
            self.assertIn('not taken: the host has another window open', results[key][1])
        self.assertFalse((self.base / 'out' / 'pictures').exists())
        self.assertFalse((self.base / 'out' / 'trees').exists())

    def test_no_picture_or_tree_is_taken_while_a_dialog_is_open(self):
        (self.base / 'Downloads').mkdir()
        # A dialog that is open before anything was chosen, as one that came up late would be.
        pathlib.Path(os.environ['FAKE_COUNTER'] + '.dialog').write_text('open', encoding='utf-8')
        status, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(status, 0)
        for key in ('au.picture.opened', 'au.tree.opened'):
            self.assertEqual(results[key][0], 'fail')
            self.assertIn("'Open'", results[key][1])
        self.assertFalse((self.base / 'out' / 'pictures' / 'au-opened.png').exists())
        self.assertFalse((self.base / 'out' / 'trees' / 'au-opened.txt').exists())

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

    def test_without_a_dialog_no_path_is_typed_and_reaper_is_stopped(self):
        # No dialog in the time allowed: one may yet open, so nothing more is typed, shown or asked.
        with mock.patch.object(trial, 'DIALOG_WAIT', 1), mock.patch.dict(os.environ, {'FAKE_NO_DIALOG': '1'}):
            status, results = self.run_trial(
                '--reaper',
                str(self.reaper),
                '--window-tool',
                str(executable(self.base / 'window_tool', FAKE_WINDOW_TOOL)),
            )
        self.assertEqual(status, 0)
        self.assertEqual(results['window.list.choose.dialog'][0], 'fail')
        self.assertNotIn('window.list.choose.path', results)
        self.assertIn('no dialog was seen within 1 s', results['reaper.stopped'][1])
        for key in ('window.picture.list-chosen', 'window.tree.list-chosen', 'list.loaded', 'reaper.quit'):
            self.assertNotIn(key, results)
        self.assertFalse((self.base / 'out' / 'serve-at-quit.rpp').exists())
        self.assertFalse(self.trial_reaper_runs())

    def test_the_audio_unit_part_alone(self):
        (self.base / 'Downloads').mkdir()
        folder = self.base / 'au-only'
        with mock.patch('sys.stdout'):
            status = trial.main(
                [
                    '--skip-reaper',
                    '--folder',
                    str(folder),
                    '--au-filter',
                    str(self.package / trial.ECHO_44 / 'filter.cfg'),
                    '--window-tool',
                    str(executable(self.base / 'window_tool', FAKE_WINDOW_TOOL)),
                    '--au-tool',
                    str(executable(self.base / 'au_host', FAKE_AU_HOST)),
                ]
            )
        self.assertEqual(status, 0)
        text = (folder / 'trial-results.tsv').read_text(encoding='utf-8')
        self.assertIn('reaper\tskip', text)
        self.assertIn('au.window-opened\tpass', text)

    def mac_tools(self):
        return (
            '--window-tool',
            str(executable(self.base / 'window_tool', FAKE_WINDOW_TOOL)),
            '--au-tool',
            str(executable(self.base / 'au_host', FAKE_AU_HOST)),
        )

    def test_the_copy_in_downloads_is_in_a_new_folder_and_nothing_else_is_removed(self):
        downloads = self.base / 'Downloads'
        # The example names its impulse response; something else is beside it.
        example = self.package / trial.ECHO_44
        (example / 'filter.cfg').write_text('44100 2 2 0\n0 0\n0 0\nimpulse.wav\n0\n0\n0\n', encoding='utf-8')
        (example / 'impulse.wav').write_bytes(b'x')
        (example / 'unrelated.txt').write_text('not the filter', encoding='utf-8')
        (example / 'folder').mkdir()
        # A folder under the name an earlier version would have used, and one like the new names.
        for name in (f'convolver-trial-{os.getpid()}', 'convolver-trial-abc12345'):
            (downloads / name / trial.ECHO_44.name).mkdir(parents=True)
            (downloads / name / trial.ECHO_44.name / 'filter.cfg').write_text('mine', encoding='utf-8')
            (downloads / name / 'mine.txt').write_text('mine', encoding='utf-8')
        before = sorted(str(path.relative_to(downloads)) for path in downloads.rglob('*'))
        seen = []
        original = trial.Window.choose_file

        def choose_file(window, key, path):
            if key == 'downloads':
                seen.append(sorted(item.name for item in path.parent.iterdir()))
                seen.append(path)
            return original(window, key, path)

        with mock.patch.object(trial.Window, 'choose_file', choose_file):
            status, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['au.downloads.path'][0], 'pass')
        # The copy held the filter under another name and the file it names, in a folder of its own.
        self.assertEqual(seen[0], ['impulse.wav', 'in-downloads.cfg'])
        self.assertEqual(seen[1].parent.parent.parent, downloads)
        self.assertNotIn(seen[1].parent.parent.name, (f'convolver-trial-{os.getpid()}', 'convolver-trial-abc12345'))
        self.assertEqual(sorted(str(path.relative_to(downloads)) for path in downloads.rglob('*')), before)
        self.assertNotIn('au.downloads-left', results)

    def test_what_appears_in_the_copy_is_left_and_reported(self):
        downloads = self.base / 'Downloads'
        downloads.mkdir()
        original = trial.Window.choose_file

        def choose_file(window, key, path):
            if key == 'downloads':
                (path.parent / 'added-by-someone.txt').write_text('theirs', encoding='utf-8')
            return original(window, key, path)

        with mock.patch.object(trial.Window, 'choose_file', choose_file):
            status, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(status, 0)
        left = [path.name for path in downloads.rglob('*') if path.is_file()]
        self.assertEqual(left, ['added-by-someone.txt'])
        self.assertEqual(results['au.downloads-left'][0], 'info')

    def test_a_filter_that_is_more_than_an_example_is_not_copied(self):
        (self.base / 'Downloads').mkdir()
        with mock.patch.object(trial, 'COPY_FILES', 0):
            status, results = self.run_trial('--skip-reaper', *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['au.downloads'][0], 'skip')
        self.assertIn('more than an example', results['au.downloads'][1])
        self.assertEqual(list((self.base / 'Downloads').iterdir()), [])
        self.assertEqual(results['au.keys.return-sets'][0], 'pass')

    def stopped_run(self, **environment):
        wait = trial.Session.wait
        quick = mock.patch.object(
            trial.Session,
            'wait',
            lambda session, number, timeout, meanwhile=None: wait(session, number, min(timeout, 1.5), meanwhile),
        )
        (self.base / 'Downloads').mkdir()
        with quick, mock.patch.dict(os.environ, environment):
            return self.run_trial('--reaper', str(self.reaper), *self.mac_tools())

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
                later = [key for key in results if key.split('.')[0] in ('six', 'undo', 'window', 'list', 'play')]
                self.assertEqual(later, [])
                self.assertNotIn('reaper.quit', results)
                # The stand-in was stopped, and the part that needs no REAPER still ran.
                self.assertFalse(self.trial_reaper_runs())
                self.assertEqual(results['au.keys.return-sets'][0], 'pass')
                shutil.rmtree(self.base / 'out')
                shutil.rmtree(self.base / 'Downloads')
                pathlib.Path(os.environ['FAKE_COUNTER']).unlink(missing_ok=True)
                for name in ('.gain', '.typed', '.list', '.dialog'):
                    pathlib.Path(os.environ['FAKE_COUNTER'] + name).unlink(missing_ok=True)

    def trial_reaper_runs(self):
        listing = subprocess.run(['ps', '-eo', 'args'], capture_output=True, text=True, check=False).stdout
        return any(str(self.reaper) in line for line in listing.splitlines())

    def test_an_interrupted_run_stops_its_host_and_removes_its_copy(self):
        downloads = self.base / 'Downloads'
        downloads.mkdir()
        (downloads / 'mine.txt').write_text('mine', encoding='utf-8')
        recent = self.base / 'recent-filters.txt'
        recent.write_text('/music/mine.cfg\n', encoding='utf-8')
        environment = {
            **os.environ,
            'HOME': str(self.base),
            'FAKE_PAUSE_AT': 'in-downloads',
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
        end = time.monotonic() + 60
        while not paused.exists() and process.poll() is None and time.monotonic() < end:
            time.sleep(0.05)
        self.assertTrue(paused.exists(), 'the trial did not reach the copy in Downloads')
        self.assertEqual(len(list(downloads.iterdir())), 2)
        self.assertEqual(len(recent.read_text(encoding='utf-8').splitlines()), 3)
        process.send_signal(signal.SIGTERM)
        output, _ = process.communicate(timeout=60)
        self.assertEqual(process.returncode, 130, output)
        self.assertIn('trial: interrupted (signal 15)', output)
        self.assertEqual([path.name for path in downloads.iterdir()], ['mine.txt'])
        self.assertEqual(recent.read_text(encoding='utf-8'), '/music/mine.cfg\n')
        listing = subprocess.run(['ps', '-eo', 'args'], capture_output=True, text=True, check=False).stdout
        self.assertFalse([line for line in listing.splitlines() if str(self.base / 'au_host') in line], listing)

    def test_a_reaper_that_does_not_start_the_script_leaves_the_audio_unit_part(self):
        status, results = self.stopped_run(FAKE_REAPER='exit')
        self.assertEqual(status, 0)
        self.assertEqual(results['reaper.started'][0], 'fail')
        self.assertIn('REAPER wrote no start-up messages', results['reaper.started'][1])
        self.assertNotIn('rates.48000', results)
        self.assertEqual(results['au.keys.return-sets'][0], 'pass')

    def test_what_reaper_asks_on_a_first_start_is_answered_in_its_own_window(self):
        with mock.patch.object(trial.Session, 'look', 0.2), mock.patch.dict(os.environ, {'FAKE_REAPER': 'asks'}):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools()[:2])
        self.assertEqual(status, 0)
        self.assertIn('answered "You have not yet selected an audio device" with', results['reaper.first-start'][1])
        answered = pathlib.Path(os.environ['FAKE_COUNTER'] + '.answered').read_text(encoding='utf-8')
        self.assertEqual(answered, 'You have not yet selected an audio device: No')
        self.assertNotIn('reaper.started', results)
        self.assertEqual(results['reaper.quit'][0], 'pass')

    def test_an_interrupt_while_a_failed_start_is_recorded_leaves_no_reaper(self):
        wait = trial.Session.wait
        quick = mock.patch.object(
            trial.Session,
            'wait',
            lambda session, number, timeout, meanwhile=None: wait(session, number, min(timeout, 1.5), meanwhile),
        )
        interrupted = mock.patch.object(trial.Trial, 'not_started', side_effect=KeyboardInterrupt('Control-C'))
        with quick, interrupted, mock.patch.dict(os.environ, {'FAKE_REAPER': 'slow'}):
            status, _ = self.run_trial('--reaper', str(self.reaper))
        self.assertEqual(status, 130)
        self.assertFalse(self.trial_reaper_runs())

    def test_no_key_is_pressed_while_another_program_is_in_front(self):
        (self.base / 'Downloads').mkdir()
        with mock.patch.dict(os.environ, {'FAKE_NOT_IN_FRONT': 'all'}):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools())
        self.assertEqual(status, 0)
        for part in ('window', 'au'):
            self.assertEqual(results[f'{part}.stopped'][0], 'fail')
            self.assertIn('no key was pressed', results[f'{part}.stopped'][1])
            self.assertIn('the rest of this part was not run', results[f'{part}.stopped'][1])
        # The window part ended at its first key; REAPER itself still answered and quit.
        self.assertIn('window.show.Details', results)
        self.assertNotIn('window.keys.return-sets', results)
        self.assertNotIn('list.loaded', results)
        self.assertEqual(results['reaper.quit'][0], 'pass')
        self.assertEqual(list((self.base / 'Downloads').iterdir()), [])
        self.assertFalse(pathlib.Path(os.environ['FAKE_COUNTER'] + '.typed').exists())

    def test_a_dialog_open_with_another_program_in_front_ends_reaper_unasked(self):
        with mock.patch.dict(os.environ, {'FAKE_NOT_IN_FRONT': 'path'}):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools()[:2])
        self.assertEqual(status, 0)
        self.assertEqual(results['window.keys.return-sets'][0], 'pass')
        self.assertEqual(results['reaper.stopped'][0], 'fail')
        self.assertIn('a file dialog was open when another program came to the front', results['reaper.stopped'][1])
        self.assertNotIn('reaper.quit', results)
        self.assertFalse((self.base / 'out' / 'serve-at-quit.rpp').exists())
        self.assertFalse(self.trial_reaper_runs())

    def test_convolvers_own_lists_are_put_back(self):
        (self.base / 'Downloads').mkdir()
        recent = self.base / 'recent-filters.txt'  # Beside the log that CONVOLVER_LOG names.
        recent.write_text('/music/mine.cfg\n', encoding='utf-8')
        view = self.base / 'response-view.txt'
        original = trial.Window.views

        def views(window):
            view.write_text('view=decay\n', encoding='utf-8')  # As the window does when a view is chosen.
            return original(window)

        with mock.patch.object(trial.Window, 'views', views), mock.patch.dict(os.environ, {'FAKE_RECENT': str(recent)}):
            status, results = self.run_trial('--reaper', str(self.reaper), *self.mac_tools())
        self.assertEqual(status, 0)
        self.assertEqual(results['list.loaded'][0], 'pass')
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


if __name__ == '__main__':
    unittest.main()
