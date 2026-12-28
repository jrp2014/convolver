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
import stat
import struct
import subprocess
import sys
import tempfile
import textwrap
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
# effect is switched off. FAKE_REAPER=exit quits before answering.
FAKE_REAPER = textwrap.dedent(
    r"""
    #!/usr/bin/env python3
    import os, re, struct, sys, time
    if os.environ.get('FAKE_REAPER') == 'exit':
        sys.exit(3)
    text = open(sys.argv[-1], encoding='utf-8').read()
    config = dict(re.findall(r'^  (\w+) = "(.*)",$', text, re.MULTILINE))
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
# last, up to FAKE_WINDOWS (2: the host's own and the one it then shows), and
# a dialog from Choose Filter until a path is typed (with FAKE_WINDOWS=99 it
# stays open, with FAKE_NO_DIALOG none opens, and FAKE_ACCESSIBILITY=no is a
# missing permission); the tree names the
# list, and the Gain box takes what is typed: Return sets it, where the
# stand-in REAPER reads it, and Escape drops it.
FAKE_WINDOW_TOOL = textwrap.dedent(
    """
    #!/usr/bin/env python3
    import os, sys
    command = sys.argv[1]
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
            print(f'{number}\\t0\\ton-screen\\t0,0,{600 + number},400\\tConvolver')
        if os.path.exists(counter + '.dialog'):
            print('900\\t0\\ton-screen\\t0,0,500,300\\tOpen')
    elif command == 'choose' and sys.argv[3] == 'Choose Filter':
        if 'FAKE_NO_DIALOG' not in os.environ:
            open(os.environ['FAKE_COUNTER'] + '.dialog', 'w').write('open')
        print('chose Choose File')
    elif command == 'tree':
        print('\\n'.join(['AXWindow title="Convolver"'] + ['  AXStaticText value="echo-48k-repeat-96k.txt"'] * 6))
    elif command == 'path':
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
    print('READY pid=' + str(os.getpid()), flush=True)
    time.sleep(60)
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
            ('caffeinate', '#!/bin/sh\nshift\nexec "$@"\n'),
        ):
            executable(base / 'stubs' / name, text)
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

    def run_script(self, commit='abc123', **extra):
        return subprocess.run(
            ['bash', str(ROOT / 'scripts' / 'smoke_trial.sh'), commit, str(self.base / 'out')],
            env={**self.environment, **extra},
            capture_output=True,
            text=True,
            check=False,
        )

    def test_a_run_leaves_a_zip_of_the_results_without_the_sound_or_the_package(self):
        result = self.run_script(CONVOLVER_TRIAL='script-only')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('The trial ended with status 0.', result.stdout)
        with zipfile.ZipFile(self.base / 'out.zip') as archive:
            names = archive.namelist()
            results = archive.read('results/trial-results.tsv').decode('utf-8')
        self.assertIn('trial-log.txt', names)
        self.assertIn('tools/smoke/trial.py', names)
        self.assertEqual([name for name in names if name.endswith('.wav') or 'Convolver-0.0.0' in name], [])
        self.assertIn('rates.48000\tpass', results)
        self.assertIn('window\tskip', results)
        self.assertTrue(any(self.base.glob('out/results/*.wav')))

    def test_a_missing_permission_stops_it_before_reaper_starts(self):
        result = self.run_script(FAKE_ACCESSIBILITY='no')
        self.assertEqual(result.returncode, 3, result.stdout + result.stderr)
        self.assertIn('screen=yes accessibility=no', result.stdout)
        self.assertIn('Then run the same command again. Nothing was run.', result.stdout)
        self.assertFalse((self.base / 'out' / 'results').exists())
        self.assertFalse((self.base / 'out.zip').exists())

    def test_a_commit_or_a_release_that_is_not_there_runs_nothing(self):
        result = self.run_script(commit='other')
        self.assertEqual(result.returncode, 2)
        self.assertIn('Could not fetch scripts/reaper_check.py from other. Nothing was run.', result.stdout)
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
        with exits, self.assertRaisesRegex(trial.RefusedError, 'REAPER exited \\(status 3\\)'):
            trial.Session(str(self.reaper), self.base)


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
        patches = [
            mock.patch.object(trial.reaper_check, 'reaper_running', lambda: False),
            mock.patch.object(trial, 'SCREENCAPTURE', str(executable(base / 'screencapture', FAKE_SCREENCAPTURE))),
            mock.patch.object(trial, 'SIPS', str(executable(base / 'sips', FAKE_SIPS))),
            mock.patch.object(trial, 'INSTALLED_EXAMPLES', base / 'none'),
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

    def test_a_dialog_that_stays_open_is_closed_and_the_list_not_counted(self):
        with mock.patch.dict(os.environ, {'FAKE_WINDOWS': '99'}):
            status, results = self.run_trial(
                '--reaper',
                str(self.reaper),
                '--window-tool',
                str(executable(self.base / 'window_tool', FAKE_WINDOW_TOOL)),
            )
        self.assertEqual(status, 0)
        self.assertEqual([key for key in results if key.endswith('.stopped')], [])
        self.assertEqual(results['window.list.choose.dialog-closed'][0], 'fail')
        self.assertEqual(results['list.loaded'][0], 'fail')
        self.assertNotIn('list.48000', results)
        self.assertTrue((self.base / 'out' / 'pictures' / 'window-list.choose-left-open-1.png').exists())

    def test_no_path_is_typed_into_reaper_without_a_dialog(self):
        with mock.patch.dict(os.environ, {'FAKE_NO_DIALOG': '1'}):
            status, results = self.run_trial(
                '--reaper',
                str(self.reaper),
                '--window-tool',
                str(executable(self.base / 'window_tool', FAKE_WINDOW_TOOL)),
            )
        self.assertEqual(status, 0)
        self.assertEqual(results['window.list.choose.dialog'][0], 'fail')
        self.assertNotIn('window.list.choose.path', results)
        self.assertEqual(results['list.loaded'][0], 'fail')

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

    def test_nothing_starts_without_a_package_reaper_or_an_empty_folder(self):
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
            with mock.patch.object(trial.reaper_check, 'reaper_running', lambda: True):
                arguments[3] = str(self.base / 'out')
                self.assertEqual(trial.main(arguments), 2)
        self.assertFalse((self.base / 'out').exists())


if __name__ == '__main__':
    unittest.main()
