#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for scripts/mac_smoke.sh (HOST-15) without a Mac.

The script runs only on jrp's Mac, once per release, and a wrong file name
or a stale Status text costs him a run, so these check in pre-commit what
can be checked anywhere: that every packaged example and first-use file it
names exists, that the Status and window texts it asks about are still the
plug-ins' own, and how it starts against stand-ins for the Mac tools.
"""

import contextlib
import io
import os
import pathlib
import re
import shlex
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

sys.dont_write_bytecode = True
ROOT = pathlib.Path(__file__).resolve().parent.parent
SCRIPT = ROOT / 'scripts' / 'mac_smoke.sh'
HELPER = ROOT / 'scripts/release/smoke.py'
TEXT = SCRIPT.read_text(encoding='utf-8') + HELPER.read_text(encoding='utf-8')
SOURCE = f'source {shlex.quote(str(SCRIPT))}\n'
sys.path.insert(0, str(HELPER.parent))
import smoke  # noqa: E402

# Texts the script asks jrp to read in Status or Convolver's window, each as
# the plug-in sources spell it (the window's ellipsis written as three dots).
PLUGIN_TEXTS = (
    'No filter loaded',
    'Active',
    'Loaded',
    'Mismatch',
    'Audio fault',
    'Sample rate',
    'Channels',
    'Could not load',
    'Still playing',
    'The new filter is for ',
    ' is running at ',
    'Choose a filter made for ',
    'Failed load details',
    'List entry',
    'Technical details',
    'Choose Filter',
    'Choose File...',
    'Copy Diagnostics',
    'Auto (Estimated)',
    'macOS prevents this Audio Unit from reading ',
    'Music/Convolver',
    'Try an Example',
    'Reservoir',
    'reservoir.txt',
    'About these figures',
)


def plugin_sources():
    text = [
        path.read_text(encoding='utf-8', errors='replace')
        for folder in ('portable', 'plugins', 'include')
        for path in (ROOT / folder).rglob('*')
        if path.suffix in {'.cpp', '.hpp', '.h', '.mm'}
    ]
    return '\n'.join(text).replace('…', '...')


class ScriptText(unittest.TestCase):
    def test_bash_parses_it(self):
        subprocess.run(['bash', '-n', str(SCRIPT)], check=True)

    def test_packaged_examples_it_names_are_generated(self):
        generator = (ROOT / 'scripts' / 'release' / 'generate_examples.py').read_text(encoding='utf-8')
        rates = re.search(r'for rate in \(([^)]*)\)', generator).group(1)
        kinds = re.search(r'for kind in \(([^)]*)\)', generator).group(1)
        generated = {
            f'{kind}-{rate}-{layout}'
            for rate in re.findall(r'\d+', rates)
            for kind in re.findall(r"'(\w+)'", kinds)
            for layout in ('mono', 'stereo')
        }
        named = set(re.findall(r'\b(?:identity|echo|repeat)-\d+-(?:mono|stereo)\b', TEXT))
        self.assertTrue(named, 'the script names no packaged example')
        self.assertLessEqual(named, generated, f'not generated: {sorted(named - generated)}')

    def test_first_use_files_it_names_exist(self):
        for relative in (
            'first-use/formats/formats.txt',
            'host-audio/transients-48000-stereo.wav',
            'host-audio/generate.py',  # Makes the package's 44.1 kHz copy.
        ):
            name = relative.split('/')[-1]
            if relative.startswith('host-audio/'):
                name = 'transients-'
            self.assertIn(name, TEXT)
            self.assertTrue((ROOT / 'examples' / relative).is_file(), relative)

    def test_list_entries_it_asks_about_are_in_formats_txt(self):
        entries = (ROOT / 'examples/first-use/formats/formats.txt').read_text(encoding='utf-8').split()
        for asked in ('stereo/filter.cfg', 'stereo-96000.cfg', 'crossover/filter.cfg'):
            self.assertIn(asked, TEXT)
            self.assertTrue(any(entry.endswith(asked) for entry in entries), asked)

    def test_screenshots_replace_the_guides_images(self):
        # jrp, 13 December 2026: the candidate's smoke test retakes the
        # guides' Mac images, each named after the image it replaces.
        names = [call.args[0] for call in self.walk('window')[1]]
        self.assertEqual(
            sorted(names),
            ['mac-installer-destination', 'window-rate-mismatch', 'window-reaper-stereo', 'window-refused-rate'],
        )
        for name in names:
            self.assertTrue((ROOT / 'docs/use/images' / f'{name}.jpg').is_file(), name)

    def test_status_and_window_texts_are_the_plugins_own(self):
        sources = plugin_sources()
        for text in PLUGIN_TEXTS:
            self.assertTrue(text.strip() in TEXT, f'the script no longer asks about {text!r}')
            self.assertTrue(text in sources, f'the plug-ins no longer say {text!r}')

    def test_audio_fault_check_leaves_out_auval_only(self):
        # jrp's 1.2.7 run failed on 39 lines that auval's deliberate calls
        # make; a host's line, GarageBand's plug-in process included, still fails.
        function = SOURCE + 'VERSION=1.2.7 COMMIT=abcdef1234567890\n'
        prefix = '2026-12-10 20:12:49 Convolver 1.2.7 '
        auval = prefix + 'Audio Unit #2 in auval (process 9334): Audio fault: more frames than its largest block.'
        cases = {
            (): 1,
            (auval,): 1,
            (auval, prefix.replace('1.2.7', '1.2.6') + 'VST3 #1 in REAPER (process 3): Filter loaded.'): 1,
            (prefix.replace('1.2.7', '1.2.7+gabcdef123456') + 'VST3 #1 in REAPER (process 3): Filter loaded.',): 0,
            (prefix.replace('1.2.7', '1.2.7+g111111111111') + 'VST3 #1 in REAPER (process 3): Filter loaded.',): 1,
            ('no host here',): 1,
            (auval, prefix + 'VST3 #1 in REAPER (process 3): Filter loaded.'): 0,
            (auval, prefix + 'VST3 #1 in REAPER (process 3): Audio fault: no input.'): 1,
            (prefix + 'Audio Unit #1 in AUHostingServiceXPC_arrow (process 7): Audio fault: no output.',): 1,
        }
        with tempfile.TemporaryDirectory() as folder:
            log = pathlib.Path(folder) / 'convolver-log.txt'
            missing = subprocess.run(['bash', '-c', f'{function}\nno_audio_fault "$1"', 'check', str(log)], check=False)
            self.assertNotEqual(missing.returncode, 0)
            for lines, expected in cases.items():
                log.write_text('\n'.join(lines) + '\n', encoding='utf-8')
                result = subprocess.run(
                    ['bash', '-c', f'{function}\nno_audio_fault "$1"', 'check', str(log)], check=False
                )
                self.assertEqual(result.returncode != 0, bool(expected), lines)

    def test_failed_transcript_does_not_prevent_restoration(self):
        stubs = """
LOG=log VERSION=1 ARM_PKG=arm.pkg USER_VST3=vst USER_AU=au INTEL_INSTALLED=yes
mkdir vst au
tee() { cat >/dev/null; return 1; }
sudo() { echo sudo >>calls; }
installer() { echo "installer $*" >>calls; }
reset_au_cache() { :; }
restore_arm && test "$LOG_FAILED" = 1 && test -z "$INTEL_INSTALLED" && test ! -e vst && test ! -e au
"""
        with tempfile.TemporaryDirectory() as folder:
            subprocess.run(['bash', '-uc', SOURCE + stubs], cwd=folder, check=True)
            calls = (pathlib.Path(folder) / 'calls').read_text(encoding='utf-8').splitlines()
            self.assertEqual(calls, ['installer -pkg arm.pkg -target CurrentUserHomeDirectory'])

    def test_transient_log_failure_withholds_completion_even_when_writes_resume(self):
        end = 'guide() { echo "$1"; }\nfinish\n'
        setup = 'LOG=log PASSED=0 FAILED=0 FAILURES="" DIR=. SAVED=old PREVIOUS=1 SHOTS=shots\n'
        failure = 'tee() { cat >/dev/null; return 1; }\nsay "FAIL  missing"\nunset -f tee\n'
        for lost in (False, True):
            with self.subTest(lost=lost), tempfile.TemporaryDirectory() as folder:
                script = SOURCE + setup + (failure if lost else '') + end
                result = subprocess.run(['bash', '-uc', script], cwd=folder, capture_output=True, check=False)
                self.assertEqual(result.returncode, int(lost))
                log = result.stdout.decode()
                self.assertEqual('Automatic checks:' in log, not lost)
                self.assertEqual('finish' in log.splitlines(), not lost)

    def test_installs_for_the_user_and_asks_for_a_password_only_to_uninstall(self):
        # HOST-19: every installer runs for the account alone, without sudo;
        # sudo appears once, with its own prompt, to clear /Library.
        self.assertNotIn('-target /', TEXT)
        self.assertEqual(TEXT.count('installer -pkg'), 3)
        self.assertEqual(TEXT.count('-target CurrentUserHomeDirectory'), 3)
        commands = [
            line
            for line in TEXT.splitlines()
            if re.search(r'\bsudo\b', line) and not re.match(r'\s*(#|say |ask |pause )', line)
        ]
        self.assertEqual(len(commands), 1, commands)
        self.assertIn('sudo -p "Mac login password, to remove Convolver from /Library: "', commands[0])

    def test_copies_for_all_users_are_named_then_uninstalled_once(self):
        stubs = """
LOG=log
SYS_SUPPORT="$PWD/system/Application Support/Convolver"
SYS_VST3=$PWD/system/Convolver.vst3 SYS_AU=$PWD/system/Convolver.component
mkdir -p "$SYS_SUPPORT/presets" "$SYS_VST3" "$SYS_AU"
touch "$SYS_SUPPORT/presets/mine.vstpreset"
# An older uninstaller, which leaves itself behind.
printf 'rm -rf "%s"\\n' "$SYS_AU" >"$SYS_SUPPORT/uninstall.sh"
version_of() { echo 1.2.3; }
reset_au_cache() { :; }
sudo() { [ "$1" = -p ] && printf '%s\\n' "$2" >>prompts && shift 2 && "$@"; }
uninstall_for_all_users
test ! -e "$SYS_VST3" && test ! -e "$SYS_AU" && test ! -e "$SYS_SUPPORT/uninstall.sh"
test -f "$SYS_SUPPORT/presets/mine.vstpreset"
uninstall_for_all_users
"""
        with tempfile.TemporaryDirectory() as folder:
            subprocess.run(
                ['bash', '-euc', SOURCE + stubs],
                cwd=folder,
                check=True,
                stdout=subprocess.DEVNULL,
            )
            self.assertEqual(len((pathlib.Path(folder) / 'prompts').read_text(encoding='utf-8').splitlines()), 1)
            log = (pathlib.Path(folder) / 'log').read_text(encoding='utf-8')
            for name in ('Convolver.vst3 (1.2.3)', 'Convolver.component (1.2.3)', 'Convolver (tools and examples)'):
                self.assertIn(name, log)
            self.assertIn('sudo asks once for your Mac login password', log)
            self.assertIn('which holds files no uninstaller removes', log)

    def test_copies_for_all_users_go_before_each_installation(self):
        calls = [
            line.strip()
            for line in TEXT.splitlines()
            if line.strip().startswith(('uninstall_for_all_users ||', 'run installer -pkg'))
        ]
        self.assertEqual(
            [line.split()[0] for line in calls], ['uninstall_for_all_users', 'run', 'uninstall_for_all_users', 'run']
        )

    def test_a_failed_password_stops_before_any_installation(self):
        stubs = """
LOG=log SYS_SUPPORT=$PWD/support SYS_VST3=$PWD/Convolver.vst3 SYS_AU=$PWD/Convolver.component
mkdir -p "$SYS_SUPPORT"
touch "$SYS_SUPPORT/uninstall.sh"
reset_au_cache() { :; }
sudo() { return 1; }
! uninstall_for_all_users
"""
        with tempfile.TemporaryDirectory() as folder:
            subprocess.run(
                ['bash', '-euc', SOURCE + stubs],
                cwd=folder,
                check=True,
                stdout=subprocess.DEVNULL,
            )
            self.assertIn(
                'Could not remove Convolver from /Library', (pathlib.Path(folder) / 'log').read_text(encoding='utf-8')
            )

    def test_only_newer_own_copies_go_back_in_place_of_the_sessions(self):
        # The session leaves the candidate in ~/Library, and the next run
        # parks it as an own copy: that one must not come back over a newer
        # candidate. A newer copy, or one of unknown version, does.
        stubs = """
LOG=log PARKED=$PWD/parked USER_VST3_DIR=$PWD/vst3 USER_AU_DIR=$PWD/components
version_of() { cat "$1/version" 2>/dev/null || echo none; }
setup() {
  rm -rf "$PARKED" "$USER_VST3_DIR" "$USER_AU_DIR"
  mkdir -p "$PARKED/Convolver.vst3" "$USER_VST3_DIR/Convolver.vst3" "$USER_AU_DIR"
  echo 1.2.20 >"$USER_VST3_DIR/Convolver.vst3/version"
  if [ "$1" != none ]; then echo "$1" >"$PARKED/Convolver.vst3/version"; fi
}
for own in 1.2.21+g0123456789ab 1.10.0 none; do
  setup "$own"
  mkdir "$PARKED/Convolver.component"
  restore_parked
  test "$(version_of "$USER_VST3_DIR/Convolver.vst3")" = "$own"
  test -d "$USER_AU_DIR/Convolver.component"
  test ! -e "$PARKED"
done
for own in 1.2.20 1.2.19 1.1.30; do
  setup "$own"
  restore_parked
  test "$(version_of "$USER_VST3_DIR/Convolver.vst3")" = 1.2.20
  test "$(version_of "$PARKED/Convolver.vst3")" = "$own"
done
"""
        with tempfile.TemporaryDirectory() as folder:
            subprocess.run(
                ['bash', '-euc', SOURCE + stubs],
                cwd=folder,
                check=True,
                stdout=subprocess.DEVNULL,
            )
            log = (pathlib.Path(folder) / 'log').read_text(encoding='utf-8')
            self.assertIn('goes back in place of the session', log)
            self.assertIn('your own copy (1.2.19) is no newer. It stays in', log)

    def walk(self, mode, *, downloads=True):
        with tempfile.TemporaryDirectory() as root:
            folder = pathlib.Path(root)
            work = folder / 'work'
            (work / 'audible-list').mkdir(parents=True)
            (work / 'echo-44100-stereo').mkdir()
            if downloads:
                (folder / 'Downloads').mkdir()
            smoke.main(
                folder,
                'start',
                mode,
                '2',
                'a' * 40,
                '1',
                '26C62',
                '27',
                'arm64',
                'M5',
                '7.86',
                '10.4',
                'arm.pkg',
                'a' * 64,
                'intel.pkg',
                'b' * 64,
            )
            with mock.patch('builtins.input', return_value='ok'), mock.patch.object(
                smoke.Session, 'capture'
            ) as capture, mock.patch.object(pathlib.Path, 'home', return_value=folder), contextlib.redirect_stdout(
                io.StringIO()
            ):
                for step in ('previous', 'installer', 'reaper', 'garageband', 'intel', 'fault', 'finish'):
                    args = {'reaper': ['formats.txt'], 'garageband': ['examples']}.get(step, [])
                    smoke.main(folder, step, *args)
            self.assertTrue((work / 'audible-list').is_dir())
            if downloads:
                self.assertEqual(list((folder / 'Downloads').iterdir()), [])
            return smoke.read((folder / 'smoke.json').read_text(encoding='utf-8')), capture.call_args_list

    def test_observation_takes_one_answer_and_cannot_silently_skip(self):
        with tempfile.TemporaryDirectory() as root, contextlib.redirect_stdout(io.StringIO()):
            path = pathlib.Path(root) / 'smoke.json'
            data = smoke.start(
                'window',
                '2',
                'a' * 40,
                '1',
                '26C62',
                '27',
                'arm64',
                'M5',
                '7.86',
                '10.4',
                'arm.pkg',
                'a' * 64,
                'intel.pkg',
                'b' * 64,
            )
            session = smoke.Session(path, data)
            with mock.patch(
                'builtins.input',
                side_effect=['', 'yes', 'okay', 'o a "quoted" note', 'f wrong version', 's no host', EOFError],
            ):
                session.ask('G2', 'Echo?')
                session.ask('G1', 'Correct version?')
                session.ask('G3', 'Downloads?')
                with self.assertRaises(EOFError):
                    session.ask('H1', 'Echo?')
            actual = smoke.read(path.read_text(encoding='utf-8'))
            self.assertFalse(actual['finished'])
            self.assertEqual([a['result'] for a in actual['answers'].values()], ['ok', 'fail', 'skip'])
            self.assertEqual(actual['answers']['G2']['note'], 'a "quoted" note')
            with self.assertRaises(ValueError):
                session.record('answers', 'G1', 'ok', 'Version?')

    def test_host_sessions_in_each_mode(self):
        for mode in smoke.MODES:
            with self.subTest(mode=mode):
                data, shots = self.walk(mode)
                self.assertTrue(data['finished'])
                answers = data['answers']
                self.assertTrue(all(item['label'].count('?') == 1 for item in answers.values()))
                self.assertTrue(all(item['result'] == 'ok' for item in answers.values()))
                self.assertEqual(len(shots), 2 if mode == 'core' else 4)
                for key in (
                    'G1',
                    'G2',
                    'F2.badge',
                    'G3.badge',
                    'G3.audio',
                    'H1.version',
                    'H2.version',
                    'E1.version',
                    'F2.rate',
                ):
                    self.assertIn(key, answers)
                for host in ('REAPER', 'GarageBand'):
                    for key in (
                        'Q1',
                        'Q2.refused',
                        'Q2.playing',
                        'Q2.audio',
                        'Q2.focus',
                        'Q3.end',
                        'Q4.escape',
                        'Q5.on',
                        'Q5.copy',
                        'Q5.copy.stopped',
                        'Q6.text',
                        'Q8.layout',
                        'M1.button',
                        'M1.announcement',
                        'Q6.wide',
                        'Q7',
                        'Q8.keys',
                        'M1.copy',
                    ):
                        self.assertEqual(f'{host}.{key}' in answers, mode != 'core')
                    self.assertEqual(f'{host}.Q7.restart' in answers, mode == 'extended')
                for key in (
                    'F3.echo',
                    'F3.files',
                    'F4.rate48',
                    'F4.rate96',
                    'F5.badge',
                    'F5.channels',
                    'I3.badge',
                    'F4.stereo',
                    'F5.labels',
                    'F6.plot',
                    'G4.plot',
                    'I1',
                    'I2',
                    'I3.rates',
                ):
                    self.assertEqual(key in answers, mode == 'extended')
                self.assertEqual('M2.text' in answers, mode != 'core')
        self.assertEqual(self.walk('core', downloads=False)[0]['answers']['G3']['result'], 'skip')

    def test_shell_records_the_version_it_actually_found(self):
        with tempfile.TemporaryDirectory() as root:
            script = (
                SOURCE
                + r"""
DIR=. LOG=log WORK=$1 PASSED=0 FAILED=0 FAILURES=""
guide start core 2 abc 1 build mac arm64 M5 REAPER GarageBand arm.pkg a intel.pkg b
version_of() { echo 1; }
installed C.au "Audio Unit is 2" unused 2
installed B.vst3 "VST3 before upgrade" unused 1
"""
            )
            subprocess.run(
                ['bash', '-uc', script, 'check', str(HELPER.parent)], cwd=root, check=True, stdout=subprocess.DEVNULL
            )
            data = smoke.read((pathlib.Path(root) / 'smoke.json').read_text(encoding='utf-8'))
            self.assertFalse(data['finished'])
            self.assertEqual(data['automatic']['C.au'], {'label': 'Audio Unit is 2', 'result': 'fail', 'note': '1'})
            self.assertEqual(data['automatic']['B.vst3']['result'], 'pass')


class StartWithStandIns(unittest.TestCase):
    """Runs the script's start with stand-ins for the Mac's own tools."""

    def setUp(self):
        self.tmp = pathlib.Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.bin = self.tmp / 'bin'
        self.bin.mkdir()
        self.home = self.tmp / 'home'
        self.home.mkdir()
        self.stand_in('sw_vers', 'echo 26.0')
        self.stand_in('defaults', 'exit 1')
        self.stand_in('sysctl', 'echo stand-in')
        self.stand_in('gh', 'echo v1.2.2')

    def stand_in(self, name, body):
        path = self.bin / name
        path.write_text(f'#!/bin/sh\n{body}\n', encoding='utf-8')
        path.chmod(path.stat().st_mode | stat.S_IXUSR)

    def run_script(self, *arguments):
        environment = dict(os.environ, HOME=str(self.home), PATH=f'{self.bin}{os.pathsep}{os.environ["PATH"]}')
        return subprocess.run(
            ['bash', str(SCRIPT), *arguments],
            check=False,
            env=environment,
            stdin=subprocess.DEVNULL,
            capture_output=True,
            text=True,
            timeout=60,
        )

    def candidates(self, version):
        folder = self.tmp / 'run'
        for machine in ('arm64', 'x86_64'):
            (folder / f'candidate-macos-{machine}').mkdir(parents=True)
            base = folder / f'candidate-macos-{machine}'
            (base / f'macos-{machine}-candidate.json').write_text(
                f'{{"version": "{version}", "source_commit": "{"a" * 40}", "assets": [], "platform": {{}}}}',
                encoding='utf-8',
            )
            for suffix in ('pkg', 'zip'):
                (base / f'Convolver-{version}-macos-{machine}.{suffix}').write_bytes(b'')
        return folder

    def test_refuses_a_folder_without_both_candidates(self):
        result = self.run_script(str(self.tmp / 'empty'))
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('Both Mac candidates are needed', result.stdout)

    @unittest.skipUnless(pathlib.Path('/usr/bin/python3').exists(), 'the script reads receipts with /usr/bin/python3')
    def test_asks_for_previous_when_the_candidate_is_already_the_latest_release(self):
        result = self.run_script(str(self.candidates('1.2.2')))
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('Give the published release before 1.2.2 as the third argument (PREVIOUS)', result.stdout)
        self.assertIn("the latest published release is '1.2.2'", result.stdout)

    @unittest.skipUnless(pathlib.Path('/usr/bin/python3').exists(), 'the script reads receipts with /usr/bin/python3')
    def test_takes_the_latest_release_as_previous_by_default(self):
        # The run goes on to the Mac-only checks, which fail here without
        # pausing (no terminal); only what it chose as PREVIOUS matters.
        for name in (
            'pkgutil',
            'xcrun',
            'xattr',
            'spctl',
            'unzip',
            'curl',
            'arch',
            'sudo',
            'installer',
            'killall',
            'open',
            'auval',
            'pkill',
            'lipo',
            'codesign',
        ):
            self.stand_in(name, 'exit 1')
        log = self.tmp / 'run' / 'smoke-log.txt'
        self.run_script(str(self.candidates('1.3.0')), '')
        self.assertIn(f'Candidate 1.3.0, commit {"a" * 40}; previous release 1.2.2', log.read_text(encoding='utf-8'))


if __name__ == '__main__':
    unittest.main()
