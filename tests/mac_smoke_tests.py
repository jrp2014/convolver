#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for scripts/mac_smoke.sh (HOST-15) without a Mac.

The script runs only on jrp's Mac, once per release, and a wrong file name
or a stale Status text costs him a run, so these check in pre-commit what
can be checked anywhere: that every packaged example and first-use file it
names exists, that the Status and window texts it asks about are still the
plug-ins' own, how it starts, and what a whole session in each mode
asks and records, against stand-ins for the Mac's tools.
"""

import hashlib
import json
import os
import pathlib
import re
import shlex
import shutil
import stat
import subprocess
import sys
import tempfile
import textwrap
import unittest
from unittest import mock

sys.dont_write_bytecode = True
ROOT = pathlib.Path(__file__).resolve().parent.parent
SCRIPT = ROOT / 'scripts' / 'mac_smoke.sh'
TEXT = SCRIPT.read_text(encoding='utf-8')
SOURCE = f'source {shlex.quote(str(SCRIPT))}\n'
sys.path.insert(0, str(ROOT / 'scripts' / 'release'))
import evidence  # noqa: E402

# Texts the script asks jrp to read in Status or Convolver's window, each as
# the plug-in sources spell it (the window's ellipsis written as three dots).
PLUGIN_TEXTS = (
    'No filter loaded',
    'Choose a filter to start.',
    'earlier Manual gain',
    'Solo',
    'Clear Solo',
    'Never play unfiltered sound',
    'Reset All Alignment',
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
    # Part N: what is new since the previous release.
    # The buttons and the menu name a filter after these: Play B, Remove B.
    'Play ',
    'Remove ',
    ', 1 of ',
    ' skipped',
    'Compare With Another Filter',
    'Start Blind Test',
    'I Prefer This One',
    'Again',
    'Reveal',
    'Auto-Reload While Window Is Open',
    'Keep Now',
    'Choose Folder of Rates...',
    'Rates in this list',
    'Save Aligned Copy...',
    'Use the Copy',
    'Speakers beside Response',
    'Clear Peaks',
    'Input peak',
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
        # guides' Mac images. Keep the capture names stable across releases.
        names = re.findall(r'^\s*shot ([a-z0-9-]+) ', TEXT, re.MULTILINE)
        # The guide currently illustrates Response and Outputs with the
        # Audio Unit. The real-host walk captures their VST3 counterparts.
        targets = {
            'mac-installer-destination': ('install', 'mac-installer-destination.jpg'),
            'window-rate-mismatch': ('troubleshooting', 'window-rate-mismatch.png'),
            'window-reaper-response': ('plugin-window', 'window-response.png'),
            'window-reaper-stereo': ('line-up-speakers', 'window-outputs.png'),
            'window-refused-rate': ('plugin-window', 'window-refused-rate.png'),
        }
        self.assertCountEqual(names, targets)
        guide = ROOT / 'docs/use'
        for page, image in targets.values():
            self.assertTrue((guide / 'images' / image).is_file(), image)
            self.assertIn(f'images/{image}', (guide / f'{page}.md').read_text(encoding='utf-8'))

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

    def test_messages_match_on_screen_and_in_the_transcript(self):
        with tempfile.TemporaryDirectory() as folder:
            script = (
                SOURCE
                + """LOG=log
say '100% wet' 'two  spaces'
say ''
say '-n'
"""
            )
            output = subprocess.check_output(['bash', '-uc', script], cwd=folder)
            self.assertEqual(output, b'100% wet two  spaces\n\n-n\n')
            self.assertEqual((pathlib.Path(folder) / 'log').read_bytes(), output)

    def test_closed_output_pipe_still_writes_the_log_and_runs_cleanup(self):
        # With no candidates this stops before any host or installer runs.
        with tempfile.TemporaryDirectory() as folder:
            reader, writer = os.pipe()
            os.close(reader)
            with os.fdopen(writer, 'wb') as pipe:
                result = subprocess.run(
                    ['bash', str(SCRIPT), folder],
                    env=dict(os.environ, HOME=folder, CONVOLVER_SMOKE='short'),
                    stdout=pipe,
                    stderr=subprocess.PIPE,
                    check=False,
                    timeout=10,
                )
            self.assertEqual(result.returncode, 1, result.stderr)
            self.assertIn(b'Smoke output is incomplete. Could not write to the terminal or ', result.stderr)
            self.assertIn('Both Mac candidates', (pathlib.Path(folder) / 'smoke-log.txt').read_text(encoding='utf-8'))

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
        end = 'finish\n'
        setup = 'LOG=log RESULTS=results PASSED=0 FAILED=0 FAILURES="" DIR=. SAVED=old PREVIOUS=1 SHOTS=shots\n'
        failure = 'LOG=.\nsay "FAIL  missing"\nLOG=log\n'
        for lost in (False, True):
            with self.subTest(lost=lost), tempfile.TemporaryDirectory() as folder:
                script = SOURCE + setup + (failure if lost else '') + end
                result = subprocess.run(['bash', '-uc', script], cwd=folder, capture_output=True, check=False)
                self.assertEqual(result.returncode, int(lost))
                log = result.stdout.decode()
                self.assertEqual('Automatic checks:' in log, not lost)
                self.assertEqual((pathlib.Path(folder) / 'results').exists(), not lost)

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

    def ask(self, folder, script, answers):
        return subprocess.run(
            ['bash', '-uc', SOURCE + 'LOG=log RESULTS=results\n' + script],
            cwd=folder,
            text=True,
            capture_output=True,
            input=answers,
            check=False,
        )

    def test_gain_checks_keep_escape_separate_from_closing_and_host_undo(self):
        for host, steps, answers in (
            ('GarageBand', 'return escape close', 'o\nf still -3\no -3\n'),
            ('REAPER', 'return escape second undo close', 'o\nf still -3\nf\ns Close FX chain\no -3\n'),
        ):
            with self.subTest(host=host), tempfile.TemporaryDirectory() as folder:
                run = self.ask(folder, f'gain_checks {host}\n', answers)
                self.assertEqual(run.returncode, 0, run.stderr)
                results = (pathlib.Path(folder) / 'results').read_text(encoding='utf-8')
                rows = [line.split('\t') for line in results.splitlines()]
                self.assertEqual([row[1] for row in rows], [f'{host}.Q4.{step}' for step in steps.split()])
                self.assertEqual(rows[1][2::2], ['fail', 'still -3'])
                self.assertIn('Speakers or Outputs', run.stdout)
                self.assertLess(run.stdout.index('Before moving focus'), run.stdout.index('Clear Peaks'))
                if host == 'GarageBand':
                    self.assertNotIn('Escape again', run.stdout)
                    self.assertIn('Leave GarageBand project Undo alone', run.stdout)
                else:
                    self.assertLess(run.stdout.index('Escape again'), run.stdout.index('??? REAPER.Q4.escape'))
                    undo, close = run.stdout.split('??? REAPER.Q4.second')[1].split('??? REAPER.Q4.undo')
                    self.assertIn('Keep the FX chain open', undo)
                    self.assertLess(undo.index('Note the latest entry'), undo.index('set -3 with Return'))
                    self.assertIn('new Edit FX parameter', undo)
                    self.assertIn('Otherwise skip', undo)
                    self.assertIn('without Return', close)
                    self.assertEqual(rows[-2][2::2], ['skip', 'Close FX chain'])
                    self.assertEqual(rows[-1][2::2], ['ok', '-3'])

    def test_each_question_takes_one_answer_and_cannot_silently_skip(self):
        with tempfile.TemporaryDirectory() as folder:
            script = 'observe "Play it." G2 "Echo?" G2.rate "44100 Hz?" G2.window "Loaded?"\nask H1 "Echo?"\n'
            answers = '\nyes\nokay\n  o a "quoted" \\ note\nFail, wrong\trate\nskip\n'
            result = self.ask(folder, script, answers)
            # The input ends before H1: no answer is recorded for it.
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(result.stdout.count('>>> Play it.'), 1)
            self.assertEqual(
                (pathlib.Path(folder) / 'results').read_text(encoding='utf-8').splitlines(),
                [
                    'answer\tG2\tok\tEcho?\ta "quoted" \\ note',
                    'answer\tG2.rate\tfail\t44100 Hz?\twrong rate',
                    'answer\tG2.window\tskip\tLoaded?\t',
                ],
            )
            self.assertIn(
                'MANUAL: G2.rate. 44100 Hz?\n  -> fail wrong\trate',
                (pathlib.Path(folder) / 'log').read_text(encoding='utf-8'),
            )

    def test_an_answer_that_cannot_be_recorded_stops_the_session(self):
        with tempfile.TemporaryDirectory() as folder:
            (pathlib.Path(folder) / 'results').mkdir()
            result = self.ask(folder, 'ask G2 "Echo?"\necho went on\n', 'ok\n')
            self.assertNotEqual(result.returncode, 0)
            self.assertNotIn('went on', result.stdout)

    def test_it_records_the_version_it_actually_found(self):
        with tempfile.TemporaryDirectory() as folder:
            script = """PASSED=0 FAILED=0 FAILURES=""
version_of() { echo 1; }
installed C.au "Audio Unit is 2" unused 2
installed B.vst3 "VST3 before upgrade" unused 1
"""
            self.assertEqual(self.ask(folder, script, '').returncode, 0)
            self.assertEqual(
                (pathlib.Path(folder) / 'results').read_text(encoding='utf-8').splitlines(),
                ['check\tC.au\tfail\tAudio Unit is 2\t1', 'check\tB.vst3\tpass\tVST3 before upgrade\t1'],
            )

    def test_parts_run_in_the_order_the_header_gives(self):
        parts = re.findall(r'^ *say "== ([A-J])[ .0-9]', TEXT, re.MULTILINE)
        self.assertEqual(sorted(set(parts)), list('ABCDEFGHJ'))
        first = [parts.index(letter) for letter in 'ABCDEFGHJ']
        self.assertEqual(first, sorted(first))


class StandIns(unittest.TestCase):
    """A home, two candidates and stand-ins for the Mac's own tools."""

    def setUp(self):
        self.tmp = pathlib.Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.bin = self.tmp / 'bin'
        self.bin.mkdir()
        self.home = self.tmp / 'home'
        self.home.mkdir()
        self.stand_in('sw_vers', 'if [ "$1" = -buildVersion ]; then echo 26A1; else echo 26.0; fi')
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


class Start(StandIns):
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


# What the evidence needs has an answer of its own, whatever the mode.
# The short walk's questions in the order it asks them, where no script
# answers in REAPER: parts B, E and H are a script's, and a test has none
# unless it gives one.
PREVIOUS_QUESTIONS = ['B1', 'B1.window']
UPGRADE_QUESTIONS = ['E1.version', 'E1', 'E1.window', 'E2']
REAPER_STEPS = [
    'F1',
    'F1.window',
    'REAPER.Q4.return',
    'REAPER.Q4.escape',
    'REAPER.Q4.second',
    'REAPER.Q4.undo',
    'REAPER.Q4.close',
    'REAPER.large',
    'REAPER.reopen',
]
GARAGEBAND_STEPS = [
    'G1.window',
    'G1.size',
    'G2',
    'G2.window',
    'GarageBand.Q4.return',
    'GarageBand.Q4.escape',
    'GarageBand.Q4.close',
    'G3',
]
INTEL_QUESTIONS = ['H.intel', 'H2.version', 'H2.rate', 'H2', 'H1.version', 'H1.rate', 'H1', 'H1.window']
SHORT_QUESTIONS = [
    *PREVIOUS_QUESTIONS,
    'C1',
    *UPGRADE_QUESTIONS,
    *REAPER_STEPS,
    *GARAGEBAND_STEPS,
    *INTEL_QUESTIONS,
]
# What the Convolver log answers in place of a question.
FROM_LOG = ['F1.rate', 'G1.version', 'G2.rate']
# The deeper checks and their questions, as the script's deeper_keys gives them.
DEEPER = {
    name: subprocess.check_output(['bash', '-c', SOURCE + f'deeper_keys {name}'], text=True).split()
    for name in subprocess.check_output(['bash', '-c', SOURCE + 'echo $DEEPER'], text=True).split()
}
EXTENDED_QUESTIONS = [*SHORT_QUESTIONS, *(key for keys in DEEPER.values() for key in keys), 'J1']


@unittest.skipUnless(pathlib.Path('/usr/bin/python3').exists(), 'the script reads receipts with /usr/bin/python3')
class WholeSession(StandIns):
    """Runs every part of the script, in each mode, on a copy whose /Library
    and /Applications are scratch folders, with stand-ins for the Mac's tools
    and typed answers, and gives what it recorded to the evidence script."""

    def setUp(self):
        super().setUp()
        self.log = self.home / 'Library/Logs/Convolver/Convolver.log'
        for name in ('xattr', 'spctl', 'codesign', 'auval', 'killall', 'pkill', 'sleep'):
            self.stand_in(name, 'exit 0')
        # What is fetched is empty, but for the script that answers in REAPER and
        # the one that works the window when a test supplies a stand-in for it
        # (scripted(), window()). Only the window's host "compiles", and only then.
        # The look list has no entry unless a test gives the page (look()).
        (self.tmp / 'host-look.md').write_text('# Look\n\n## To look at\n\nProse.\n', encoding='utf-8')
        self.stand_in(
            'curl',
            'while [ "$1" != -o ]; do url=$1; shift; done\n'
            'case "$url" in\n'
            '  */smoke/reaper_part.py) cat "${FAKE_PART:-/dev/null}" >"$2" ;;\n'
            '  */smoke/window_part.py) cat "${FAKE_WINDOW:-/dev/null}" >"$2" ;;\n'
            f'  */docs/project/host-look.md) cat "${{FAKE_LOOK:-{self.tmp}/host-look.md}}" >"$2" || exit 22 ;;\n'
            '  *) : >"$2" ;;\n'
            'esac',
        )
        self.stand_in(
            'xcrun',
            '[ "$1" = clang ] && [ -n "$FAKE_WINDOW" ] || exit 1\n'
            'while [ "$1" != -o ]; do shift; done\n'
            ': >"$2" && chmod +x "$2"',
        )
        self.stand_in('uname', 'echo arm64')
        self.stand_in('defaults', 'cat "$2" 2>/dev/null')
        self.stand_in('arch', 'shift; exec "$@"')
        # The bundles say which package they came from, by version and machine.
        install = textwrap.dedent("""\
            package=${1##*/Convolver-}
            version=${package%%-*}
            case "$package" in *arm64*) machine=arm64 ;; *) machine=x86_64 ;; esac
            for bundle in VST3/Convolver.vst3 Components/Convolver.component; do
              contents="$HOME/Library/Audio/Plug-Ins/$bundle/Contents"
              mkdir -p "$contents/MacOS"
              echo "$version" >"$contents/Info.plist"
              echo "$machine" >"$contents/MacOS/Convolver"
            done
            formats="$HOME/Library/Application Support/Convolver/examples/first-use/formats"
            mkdir -p "$formats" && : >"$formats/formats.txt"
            """)
        # What each host then writes in the Convolver log when a person works
        # in it, dated after anything the run does: REAPER loads the VST3 and
        # GarageBand, in a process of Apple's, the Audio Unit, each as installed.
        hosts = textwrap.dedent(f"""\
            plugins="$HOME/Library/Audio/Plug-Ins"
            vst3=$(cat "$plugins/VST3/Convolver.vst3/Contents/Info.plist")
            unit=$(cat "$plugins/Components/Convolver.component/Contents/Info.plist")
            at="2099-01-01 00:00:00 Convolver"
            unit_host=${{FAKE_UNIT_HOST:-AUHostingServiceXPC_arrow}}
            {{
              for rate in 48000 96000; do
                echo "$at $vst3 VST3 #1 in REAPER (process 3): Started at $rate Hz, 2 in, 2 out."
              done
              echo "$at $unit Audio Unit #1 in $unit_host (process 4): Started at 44100 Hz."
            }} >>"{self.log}"
            """)
        self.hosts = hosts
        self.stand_in('installer', 'shift\n' + install + hosts)
        self.stand_in('open', install + hosts)
        self.stand_in('lipo', 'cat "$2"')
        self.stand_in(
            'unzip',
            'for name in echo-48000 echo-44100 repeat-96000; do mkdir -p "$4/examples/$name-stereo"; done',
        )
        # The first capture is taken and the others are skipped with Esc.
        self.stand_in(
            'screencapture', 'for file; do :; done\ncase "$file" in *mac-installer*) echo png >"$file" ;; esac'
        )
        applications = self.tmp / 'Applications'
        for name, version in (('REAPER', '7.86.0_f6d0464u'), ('GarageBand', '10.4.15')):
            contents = applications / f'{name}.app/Contents'
            (contents / 'MacOS').mkdir(parents=True)
            (contents / 'Info.plist').write_text(version + '\n', encoding='utf-8')
            (contents / 'MacOS' / name).write_text('#!/bin/sh\n', encoding='utf-8')
            (contents / 'MacOS' / name).chmod(0o755)
        (self.home / 'Downloads').mkdir()
        text = TEXT
        for real, scratch in (('/Applications/', applications), ('/Library/', self.tmp / 'system')):
            text, count = re.subn(f'=("?){real}', lambda m, to=scratch: f'={m[1]}{to}/', text)
            self.assertEqual(count, 3)
        self.script = self.tmp / 'mac_smoke.sh'
        self.script.write_text(text, encoding='utf-8')
        self.folder = self.candidates('1.3.0')
        for receipt in self.folder.rglob('*-candidate.json'):
            record = json.loads(receipt.read_text(encoding='utf-8'))
            record['platform'] = {'signed': True, 'notarized': True}
            record['assets'] = [
                {'name': path.name, 'sha256': hashlib.sha256(path.read_bytes()).hexdigest()}
                for path in receipt.parent.glob('Convolver-*')
            ]
            receipt.write_text(json.dumps(record), encoding='utf-8')

    def plugin(self, name):
        return self.home / 'Library/Audio/Plug-Ins' / name / 'Contents'

    def scripted(self, findings, *, logs=False):
        """A stand-in for scripts/smoke/reaper_part.py that finds, in each
        part, what `findings` gives for it (lines of KEY, result, detail),
        and saves the project the previous part is asked for. With `logs`
        its REAPER writes the Convolver log as the real one does: a line of
        the version it was given, dated when it is written, a second and
        more after the part began."""
        stand_in = self.tmp / 'reaper_part.py'
        stand_in.write_text(
            textwrap.dedent(f"""\
                import os, sys
                arguments = sys.argv[2:]
                named = dict(zip(arguments[::2], arguments[1::2]))
                os.mkdir(named['--folder'])
                with open(os.path.join({str(self.tmp)!r}, 'parts.txt'), 'a') as parts:
                    parts.write(' '.join(sys.argv[1:]) + '\\n')
                findings = {findings!r}.get(sys.argv[1])
                if findings is None:
                    sys.exit(2)
                if sys.argv[1] in ('previous', 'ready'):
                    open(named['--project'], 'w').write('project')
                with open(os.path.join(named['--folder'], 'results.tsv'), 'w') as results:
                    results.write(findings)
                if {logs!r}:
                    import time
                    time.sleep(1.1)
                    with open({str(self.log)!r}, 'a') as log:
                        log.write(time.strftime('%Y-%m-%d %H:%M:%S') + ' Convolver ' + named['--version']
                                  + ' VST3 #1 in REAPER (process 9): Started at 48000 Hz, 2 in, 2 out.\\n')
                """),
            encoding='utf-8',
        )
        return str(stand_in)

    PROMPTS = re.compile(r'    Press Return when done\. |    ok, fail or skip \(o, f, s\), then any details: ')

    def answers_but(self, transcript, key, answer):
        """ok to everything, as the session that printed `transcript` was
        answered, but `answer` to the question `key`."""
        before = transcript[: transcript.index(f'??? {key}.')]
        return 'ok\n' * len(self.PROMPTS.findall(before)) + answer + '\n' + 'ok\n' * 200

    def window(self, findings, pictures=('window-light-response.png',), *, zipped=True, first=None, status=0):
        """A stand-in for scripts/smoke/window_part.py that writes `findings`
        (lines of KEY, result, detail; None for none) and its pictures, and
        ends with `status`."""
        stand_in = self.tmp / 'window_part.py'
        stand_in.write_text(
            textwrap.dedent(f"""\
                import os, sys
                named = dict(zip(sys.argv[1::2], sys.argv[2::2]))
                os.mkdir(named['--folder'])
                with open(os.path.join({str(self.tmp)!r}, 'window.txt'), 'a') as said:
                    said.write(' '.join(sys.argv[1:]) + '\\n')
                findings = {findings!r}
                # `first`, when given, is what its first run finds instead.
                if {first!r} and len(open(said.name).readlines()) == 1:
                    findings = {first!r}
                if findings is None:
                    sys.exit(2)
                for kind in ('pictures', 'trees'):
                    os.mkdir(os.path.join(named['--folder'], kind))
                for name in {pictures!r}:
                    open(os.path.join(named['--folder'], 'pictures', name), 'w').write('picture')
                open(os.path.join(named['--folder'], 'trees', 'window-light-response.txt'), 'w').write('tree')
                with open(os.path.join(named['--folder'], 'results.tsv'), 'w') as results:
                    results.write(findings)
                if {zipped!r}:
                    open(named['--zip'], 'w').write('zip')
                sys.exit({status!r})
                """),
            encoding='utf-8',
        )
        return str(stand_in)

    def look(self, text):
        """A stand-in for docs/project/host-look.md at the commit under test."""
        page = self.tmp / 'look-list.md'
        page.write_text(text, encoding='utf-8')
        return str(page)

    def session(self, mode, answers='ok\n' * 200, own=None, part=None, *, stands=True, window=None, look=None):
        # Each session starts with no plug-ins of the user's own to park and none
        # parked in the same second, or with a VST3 of version `own`.
        for old in (self.home / 'Library/Audio', *self.home.glob('convolver-parked-*')):
            shutil.rmtree(old, ignore_errors=True)
        if own:
            self.plugin('VST3/Convolver.vst3').mkdir(parents=True)
            (self.plugin('VST3/Convolver.vst3') / 'Info.plist').write_text(own + '\n', encoding='utf-8')
        result = subprocess.run(
            ['bash', str(self.script), str(self.folder)],
            check=False,
            env=dict(
                os.environ,
                HOME=str(self.home),
                PATH=f'{self.bin}{os.pathsep}{os.environ["PATH"]}',
                CONVOLVER_SMOKE=mode,
                **({'FAKE_PART': part} if part else {}),
                **({'FAKE_WINDOW': window} if window else {}),
                **({'FAKE_LOOK': look} if look else {}),
                **({} if stands else {'CONVOLVER_SMOKE_SCRIPT_STANDS': 'no'}),
            ),
            input=answers,
            capture_output=True,
            text=True,
            timeout=60,
        )
        return result, (self.folder / 'smoke-results.tsv').read_text(encoding='utf-8')

    def test_a_second_receipt_is_ambiguous(self):
        receipt = next(self.folder.rglob('macos-arm64-candidate.json'))
        shutil.copy(receipt, self.folder)
        result, _ = self.session('short', '')
        self.assertIn('More than one macos-arm64-candidate.json', result.stderr)
        self.assertNotEqual(result.returncode, 0)

    def test_a_package_elsewhere_cannot_replace_the_one_beside_the_receipt(self):
        package = next(self.folder.rglob('*.pkg'))
        package.rename(self.folder / package.name)
        result, _ = self.session('short', '')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Both Mac candidates are needed', result.stdout)
        self.assertNotIn('Gatekeeper', result.stdout)

    def test_receipts_must_agree_on_the_commit(self):
        receipt = next(self.folder.rglob('macos-x86_64-candidate.json'))
        record = json.loads(receipt.read_text(encoding='utf-8'))
        record['source_commit'] = 'a' * 40 if record['source_commit'] != 'a' * 40 else 'b' * 40
        receipt.write_text(json.dumps(record), encoding='utf-8')
        result, text = self.session('short', '')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('FAIL  x86_64 files match their receipt', result.stdout)
        self.assertNotIn('A.quarantine', text)

    def test_an_unlisted_installer_stops_before_gatekeeper(self):
        receipt = next(self.folder.rglob('macos-arm64-candidate.json'))
        record = json.loads(receipt.read_text(encoding='utf-8'))
        record['assets'] = [a for a in record['assets'] if not a['name'].endswith('.pkg')]
        receipt.write_text(json.dumps(record), encoding='utf-8')
        result, text = self.session('short', '')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('FAIL  arm64 files match their receipt', result.stdout)
        self.assertNotIn('A.quarantine', text)

    def test_each_walk_asks_its_questions_and_gives_the_evidence_what_it_needs(self):
        for mode, expected in (('short', SHORT_QUESTIONS), ('extended', EXTENDED_QUESTIONS)):
            with self.subTest(mode=mode):
                result, text = self.session(mode)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                found = evidence.smoke_facts(text)
                # Extended asks the short walk, every deeper check and J1, and nothing else.
                self.assertEqual(sorted(found['answers']), sorted(expected))
                self.assertEqual(found['failed'], [])
                self.assertEqual(found['mode'], mode)
                self.assertEqual(found['versions'], {'REAPER': '7.86.0_f6d0464u', 'GarageBand': '10.4.15'})
                self.assertEqual(found['automatic']['B.vst3']['note'], '1.2.2')
                # The version and the rates are read from the Convolver log, not asked.
                for key in (*FROM_LOG, *(['F2.rate'] if mode == 'extended' else [])):
                    self.assertEqual(found['automatic'][key]['result'], 'pass', key)
                    self.assertIn('the Convolver log', found['automatic'][key]['label'])
                self.assertEqual('F2.rate' in found['automatic'], mode == 'extended')
                for test in evidence.SMOKE_TESTS:
                    self.assertIsNone(evidence.smoke_gap(found, test))
                    if mode == 'extended':
                        for key in test.get('extra_rate', [()])[0]:
                            self.assertTrue(evidence.confirmed(found, key), key)
                # The guide's pictures are the extended walk's.
                shots = 5 if mode == 'extended' else 0
                self.assertEqual(result.stdout.count('SCREENSHOT'), shots)
                self.assertEqual(result.stdout.count('SCREENSHOT skipped'), max(shots - 1, 0))
                self.assertEqual(list((self.home / 'Downloads').iterdir()), [])
                self.assertTrue((self.folder / 'work/audible-list').is_dir())
                self.assertEqual(self.installed('VST3/Convolver.vst3'), ('1.3.0', 'arm64'))
                if mode == 'short':
                    self.assertIn('Deeper checks this run asks: none', result.stdout)
                    for name in DEEPER:
                        self.assertIn(name, found['omitted'])
                    self.assertNotIn('== N.', result.stdout)
                    self.assertNotIn('Window check:', result.stdout)
                else:
                    self.assertEqual(found['omitted'], '')
                    self.assertIn('== N. The newest features', result.stdout)

    def test_the_walks_that_went_are_refused_by_name(self):
        for mode in ('core', 'window', ''):
            with self.subTest(mode=mode):
                result = subprocess.run(
                    ['bash', str(self.script), str(self.folder)],
                    check=False,
                    env=dict(os.environ, HOME=str(self.home), CONVOLVER_SMOKE=mode),
                    stdin=subprocess.DEVNULL,
                    capture_output=True,
                    text=True,
                    timeout=60,
                )
                if mode:
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn('CONVOLVER_SMOKE must be short (the default) or extended', result.stderr)
                    self.assertFalse((self.folder / 'smoke-results.tsv').exists())
                else:
                    self.assertIn('Walkthrough: short', result.stdout)

    PREVIOUS_KEYS = ('B1', 'B1.window')
    UPGRADE_KEYS = ('E1.version', 'E1', 'E1.window', 'E2')
    INTEL_KEYS = ('H.intel', 'H2.version', 'H2.rate', 'H2', 'H1.version', 'H1.rate', 'H1', 'H1.window')

    @staticmethod
    def findings(keys, result='pass', also=''):
        return ''.join(f'{key}\t{result}\twhat the script found for {key}\n' for key in keys) + also

    def test_once_its_answers_stand_a_question_the_script_answered_is_not_asked(self):
        part = self.scripted(
            {
                'previous': self.findings(self.PREVIOUS_KEYS, also='script.sound\tinfo\tnot a check\n'),
                'upgrade': self.findings((*self.UPGRADE_KEYS, 'N.pair')),
                'ready': 'script.project\tpass\tsaved\n',
                'intel': self.findings((*self.INTEL_KEYS, 'script.intel-build')),
            }
        )
        answered = {*self.PREVIOUS_KEYS, *self.UPGRADE_KEYS, *self.INTEL_KEYS}
        for mode, questions in (('short', SHORT_QUESTIONS), ('extended', EXTENDED_QUESTIONS)):
            with self.subTest(mode=mode):
                (self.tmp / 'parts.txt').unlink(missing_ok=True)
                result, text = self.session(mode, part=part)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                found = evidence.smoke_facts(text)
                self.assertIn('fact\tscript_answers\tstand\n', text)
                self.assertEqual(sorted(found['answers']), sorted(set(questions) - answered))
                self.assertEqual(found['failed'], [])
                for key in (*answered, 'N.pair', 'script.intel.intel-build', 'script.ready.project'):
                    self.assertEqual(found['automatic'][key]['result'], 'pass', key)
                    self.assertTrue(found['automatic'][key]['note'].startswith(('what the script found', 'saved')), key)
                self.assertNotIn('script.previous.sound', found['automatic'])
                # The host evidence stands on the script's answers as on a person's.
                for test in evidence.SMOKE_TESTS:
                    self.assertIsNone(evidence.smoke_gap(found, test))
                self.assertTrue(evidence.scripted(found, 'E1.version'))
                self.assertFalse(evidence.scripted(found, 'F1'))
                # Each part ran once, on its own package, version and REAPER.
                parts = (self.tmp / 'parts.txt').read_text(encoding='utf-8').splitlines()
                self.assertEqual([line.split()[0] for line in parts], ['previous', 'upgrade', 'ready', 'intel'])
                work = self.folder / 'work'
                self.assertIn(f'--package {work}/arm64 --folder {work}/script-previous --version 1.2.2', parts[0])
                self.assertIn(f'--project {work}/saved-with-1.2.2.rpp', parts[0])
                self.assertIn(f'--package {work}/arm64 --folder {work}/script-upgrade --version 1.3.0', parts[1])
                self.assertIn(f'--project {work}/saved-with-1.2.2.rpp', parts[1])
                self.assertIn(f'--package {work}/arm64 --folder {work}/script-ready --version 1.3.0', parts[2])
                self.assertIn(f'--project {work}/by-hand.rpp', parts[2])
                self.assertIn(f'--package {work}/x86_64 --folder {work}/script-intel --version 1.3.0', parts[3])
                self.assertIn(f'--reaper {work}/reaper-under-rosetta.sh', parts[3])
                # Nobody is told to open REAPER for a part the script answered.
                self.assertNotIn('Open REAPER; dismiss', result.stdout)
                self.assertNotIn('Starting REAPER under Rosetta', result.stdout)
                self.assertNotIn('play the first 7 s. Choose Show > Details.', result.stdout)
                self.assertIn('Answered by script: B1 B1.window', result.stdout)
                opens = f'Open REAPER (dismiss anything it or macOS asks first), open {work}/saved-with-1.2.2.rpp'
                self.assertEqual(result.stdout.count(opens), 0 if mode == 'short' else 1)
                if mode == 'extended':
                    self.assertIn('play the first 7 s. Still playing, choose Auto (Estimated)', result.stdout)
                # The steps by hand start from the project the script left ready.
                self.assertIn(f'open {work}/by-hand.rpp: the clip is on a track with Convolver on it', result.stdout)
                self.assertNotIn('In REAPER (open it if it is closed', result.stdout)
                # Part D's own check is then the person's first REAPER of the run.
                self.assertIn("Open REAPER once, choose this Mac's output at 48 kHz", result.stdout)

    def test_beside_a_person_every_question_is_asked_as_well_as_the_script(self):
        part = self.scripted(
            {
                'previous': self.findings(self.PREVIOUS_KEYS),
                'upgrade': self.findings(('E1.version', 'E1.window', 'E2', 'N.pair')) + self.findings(('E1',), 'fail'),
                'intel': self.findings(self.INTEL_KEYS),
            }
        )
        result, text = self.session('short', part=part, stands=False)
        found = evidence.smoke_facts(text)
        self.assertIn('fact\tscript_answers\tbeside\n', text)
        self.assertEqual(sorted(found['answers']), sorted(SHORT_QUESTIONS))
        self.assertIn('PASS  B1, by script (its question is asked as well)', result.stdout)
        self.assertNotIn('Answered by script', result.stdout)
        self.assertNotIn("Open REAPER once, choose this Mac's output at 48 kHz", result.stdout)
        # Both are kept: the script's finding as a check, the person's answer as an answer.
        self.assertEqual(found['automatic']['H1.window']['result'], 'pass')
        self.assertEqual(found['answers']['H1.window']['result'], 'ok')
        self.assertFalse(evidence.scripted(found, 'H1.window'))
        self.assertEqual(found['failed'], ['REAPER by script: E1'])
        self.assertEqual(result.returncode, 1)
        # The person's answer decides while the script only runs beside them.
        self.assertTrue(evidence.confirmed(found, 'E1'))
        self.assertEqual(evidence.observed(found, 'E1'), 'ok, the script: fail')
        # The script keeps a project of its own, and the person saves theirs.
        parts = (self.tmp / 'parts.txt').read_text(encoding='utf-8').splitlines()
        work = self.folder / 'work'
        self.assertIn(f'--project {work}/script-saved-with-1.2.2.rpp', parts[0])
        self.assertIn(f'--project {work}/script-saved-with-1.2.2.rpp', parts[1])
        self.assertIn(f'save as {work}/saved-with-1.2.2.rpp and quit REAPER', result.stdout)

    def test_only_a_whole_line_with_a_plain_key_is_a_finding(self):
        odd = 'B1\t\tpass\nB1.window pass\tpass\tspaces\n\tpass\tno key\nE9\tpass\nH2\tpass\tkept\tand a tab\nB1'
        _, text = self.session('short', part=self.scripted({'previous': odd}))
        found = evidence.smoke_facts(text)
        self.assertEqual(sorted(found['answers']), sorted(set(SHORT_QUESTIONS) - {'H2'}))
        self.assertEqual(found['automatic']['H2']['result'], 'pass')
        for key in ('B1', 'B1.window', 'E9', ''):
            self.assertNotIn(key, found['automatic'])

    def test_a_question_the_script_failed_or_could_not_try_is_asked(self):
        part = self.scripted(
            {
                'previous': self.findings(self.PREVIOUS_KEYS) + 'script.reaper\tskip\tnot started\n',
                'upgrade': self.findings(('E1.version', 'E1.window', 'E2'))
                + self.findings(('E1',), 'fail')
                + 'script.reaper\tskip\tnot started\n',
                'intel': self.findings(self.INTEL_KEYS[:4]) + self.findings(self.INTEL_KEYS[4:], 'skip'),
            }
        )
        result, text = self.session('short', part=part)
        found = evidence.smoke_facts(text)
        asked = set(found['answers'])
        self.assertLessEqual({'E1', 'H1.version', 'H1.rate', 'H1', 'H1.window'}, asked)
        self.assertFalse(asked & {'B1', 'E1.version', 'E1.window', 'E2', 'H.intel', 'H2', 'H2.rate', 'H2.version'})
        # A finding that failed is counted, whatever the person then answers.
        self.assertEqual(result.returncode, 1)
        self.assertEqual(found['failed'], ['REAPER by script: E1'])
        self.assertIn('FAIL  E1, by script: what the script found for E1', result.stdout)
        self.assertEqual(found['automatic']['H1']['result'], 'skip')
        self.assertEqual(found['answers']['E1']['result'], 'ok')
        self.assertFalse(evidence.confirmed(found, 'E1'))
        self.assertFalse(evidence.scripted(found, 'E1'))
        # The same finding from two parts is kept apart.
        self.assertEqual(found['automatic']['script.previous.reaper']['result'], 'skip')
        self.assertEqual(found['automatic']['script.upgrade.reaper']['result'], 'skip')
        # The steps left stand on their own.
        self.assertIn("open Convolver's window and play the first 7 s. Choose Show > Details.", result.stdout)
        self.assertIn('Starting REAPER under Rosetta', result.stdout)
        self.assertIn('stereo track, insert Convolver from the AU list', result.stdout)
        self.assertNotIn('Remove the VST3', result.stdout)

    def test_a_script_that_cannot_run_leaves_every_question(self):
        result, text = self.session('short', part=self.scripted({}))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        found = evidence.smoke_facts(text)
        self.assertEqual(sorted(found['answers']), sorted(SHORT_QUESTIONS))
        self.assertIn('reaper_part.py previous ended with status 2', result.stdout)
        self.assertIn('Stop. Remove the VST3 and insert Convolver from the AU list', result.stdout)

    def test_the_window_is_worked_by_script_and_its_pictures_are_kept(self):
        findings = self.findings(('window.opened', 'window.render', 'window.finished'))
        findings += 'window.sight\tinfo\tin sight: yes\nB1\tpass\tnot a finding of the window\n'
        result, text = self.session('short', window=self.window(findings))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        found = evidence.smoke_facts(text)
        # One check for all that passed, and no question fewer.
        self.assertEqual(
            found['automatic']['window.look'],
            {
                'result': 'pass',
                'label': 'Window by script',
                'note': '3 findings passed, and the script reached its end',
            },
        )
        self.assertEqual([key for key in found['automatic'] if key.startswith('window.')], ['window.look'])
        self.assertNotIn('B1', found['automatic'])
        self.assertEqual(sorted(found['answers']), sorted(SHORT_QUESTIONS))
        said = (self.tmp / 'window.txt').read_text(encoding='utf-8')
        work = self.folder / 'work'
        self.assertIn(f'--package {work}/arm64 --folder {work}/window-look', said)
        self.assertIn(f'--version 1.3.0 --host-tool {work}/smoke/trial_host --zip {self.folder}/window-look.zip', said)
        # After the new release is installed and its REAPER check, before part E.
        output = result.stdout
        self.assertLess(output.index('== D. '), output.index("== W. Convolver's window"))
        self.assertLess(output.index("== W. Convolver's window"), output.index('== E. '))
        self.assertIn('Leave it in sight and do not click in it.', output)
        # One file to send back, written by the script itself from named files.
        look = self.folder / 'window-look.zip'
        self.assertTrue(look.is_file())
        self.assertIn(f'what accessibility says of each, are in {look}.', output)
        self.assertIn(f'plus {look} and any screenshots in', output)

    def test_an_earlier_runs_pictures_are_not_taken_for_this_runs(self):
        (self.folder / 'window-look.zip').write_text('an earlier run', encoding='utf-8')
        findings = self.findings(('window.opened', 'window.finished'))
        result, _text = self.session('short', window=self.window(findings, zipped=False))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertFalse((self.folder / 'window-look.zip').exists())
        # It was moved aside with whatever else that run left, not removed.
        moved = [path.read_text(encoding='utf-8') for path in self.folder.glob('earlier-*/window-look.zip')]
        self.assertEqual(moved, ['an earlier run'])
        self.assertIn(
            f'were not put in {self.folder}/window-look.zip; they are in {self.folder}/work/window-look.', result.stdout
        )
        self.assertNotIn('window-look.zip and any screenshots', result.stdout)
        # Nor when the script was not fetched at all: the last line names no ZIP to send.
        shutil.rmtree(self.folder / 'work', ignore_errors=True)
        (self.folder / 'window-look.zip').write_text('an earlier run', encoding='utf-8')
        result, _text = self.session('short', window=None)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertFalse((self.folder / 'window-look.zip').exists())
        self.assertNotIn('window-look.zip', result.stdout)

    def test_a_script_that_did_not_reach_its_end_is_not_a_window_looked_at(self):
        # It wrote two passes and then ended with an error of its own.
        partial = self.findings(('window.opened', 'window.render'))
        result, text = self.session('short', window=self.window(partial, status=1))
        self.assertEqual(result.returncode, 1)
        found = evidence.smoke_facts(text)
        self.assertEqual(found['automatic']['window.look']['result'], 'fail')
        self.assertIn(
            'the script did not finish cleanly (status 1; reached its end: no); 2 findings passed',
            found['automatic']['window.look']['note'],
        )
        self.assertEqual(found['failed'], ['Window by script'])
        # The same with status 0 and no last finding, and with the last finding and a status.
        for findings, status in ((partial, 0), (self.findings(('window.opened', 'window.finished')), 130)):
            with self.subTest(status=status):
                shutil.rmtree(self.folder / 'work', ignore_errors=True)
                result, text = self.session('short', window=self.window(findings, status=status))
                self.assertEqual(result.returncode, 1)
                self.assertEqual(evidence.smoke_facts(text)['automatic']['window.look']['result'], 'fail')

    def test_a_window_that_was_out_of_sight_is_tried_once_more(self):
        unseen = self.findings(('window.opened',)) + self.findings(('window.out-of-sight',), 'skip')
        seen = self.findings(('window.opened', 'window.finished'))
        result, text = self.session('short', window=self.window(seen, first=unseen))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        found = evidence.smoke_facts(text)
        self.assertEqual(found['automatic']['window.look']['note'], '2 findings passed, and the script reached its end')
        self.assertNotIn('window.out-of-sight', found['automatic'])
        self.assertIn('That window was out of sight, so nothing was read from it.', result.stdout)
        said = (self.tmp / 'window.txt').read_text(encoding='utf-8').splitlines()
        work = self.folder / 'work'
        self.assertEqual(len(said), 2)
        self.assertIn(f'--folder {work}/window-look ', said[0])
        self.assertIn(f'--folder {work}/window-look-again ', said[1])
        # Twice out of sight is not tried a third time, and is a skip.
        shutil.rmtree(work, ignore_errors=True)
        (self.tmp / 'window.txt').unlink()
        result, text = self.session('short', window=self.window(unseen))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(len((self.tmp / 'window.txt').read_text(encoding='utf-8').splitlines()), 2)
        found = evidence.smoke_facts(text)
        self.assertEqual(found['automatic']['window.out-of-sight']['result'], 'skip')
        # And the window is not counted as looked at.
        self.assertEqual(found['automatic']['window.look']['result'], 'skip')
        self.assertIn('it did not reach its end', found['automatic']['window.look']['note'])
        self.assertFalse(found['failed'])

    def test_what_the_first_try_found_wrong_is_kept_when_the_window_is_tried_again(self):
        unseen = self.findings(('window.settings-restored',), 'fail') + self.findings(('window.out-of-sight',), 'skip')
        seen = self.findings(('window.opened', 'window.finished'))
        result, text = self.session('short', window=self.window(seen, first=unseen))
        self.assertEqual(result.returncode, 1)
        found = evidence.smoke_facts(text)
        self.assertEqual(found['automatic']['window.settings-restored.first-try']['result'], 'fail')
        self.assertEqual(found['failed'], ['Window by script: window.settings-restored.first-try'])
        self.assertNotIn('window.look', found['automatic'])

    def test_a_finding_of_the_window_that_failed_is_a_failed_check(self):
        findings = self.findings(('window.opened',)) + self.findings(('window.render',), 'fail')
        findings += self.findings(('window.refused',), 'skip')
        result, text = self.session('short', window=self.window(findings))
        self.assertEqual(result.returncode, 1)
        found = evidence.smoke_facts(text)
        self.assertEqual(found['failed'], ['Window by script: window.render'])
        self.assertEqual(found['automatic']['window.refused']['result'], 'skip')
        self.assertNotIn('window.look', found['automatic'])
        self.assertIn('FAIL  window.render, by script: what the script found for window.render', result.stdout)

    def test_a_window_script_that_cannot_run_is_a_skip(self):
        for window, why in ((None, 'not fetched or its host did not compile'), (self.window(None), 'no findings')):
            with self.subTest(why=why):
                result, text = self.session('short', window=window)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                found = evidence.smoke_facts(text)
                self.assertEqual(found['automatic']['window.look']['result'], 'skip')
                self.assertIn(why, found['automatic']['window.look']['note'])
                self.assertFalse((self.folder / 'window-look.zip').exists())
                shutil.rmtree(self.folder / 'work', ignore_errors=True)

    def installed(self, name):
        contents = self.plugin(name)
        return tuple(
            (contents / part).read_text(encoding='utf-8').strip() for part in ('Info.plist', 'MacOS/Convolver')
        )

    LOOK_PAGE = (
        '# What to look at\n\n## To look at\n\nEach entry is plain text.\n\n'
        '- EDGE-4: In REAPER, add a third filter to compare and click\n'
        '  Play C. Does the third filter play at once, with no gap?\n'
        '- PLUG-140, PLUG-141: Close and reopen the window. Is it the size you left it?\n\n'
        '## Elsewhere\n\n- DOC-1: not part of the list?\n'
    )

    def test_the_look_list_of_the_commit_is_asked_entry_by_entry(self):
        result, text = self.session('short', 'ok seen\n' * 200, look=self.look(self.LOOK_PAGE))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('== L. The look list', result.stdout)
        self.assertIn('2 to look at', result.stdout)
        self.assertLess(result.stdout.index('??? REAPER.reopen.'), result.stdout.index('??? L1.'))
        self.assertLess(result.stdout.index('??? L2.'), result.stdout.index('== G.'))
        found = evidence.smoke_facts(text)
        self.assertEqual(
            found['answers']['L1'],
            {
                'result': 'ok',
                'label': 'EDGE-4: In REAPER, add a third filter to compare and click Play C. '
                'Does the third filter play at once, with no gap?',
                'note': 'seen',
            },
        )
        self.assertIn('PLUG-140, PLUG-141: Close and reopen', found['answers']['L2']['label'])
        # The entries are not read from the terminal, so every later question still has its answer.
        self.assertEqual(sorted(found['answers']), sorted([*SHORT_QUESTIONS, 'L1', 'L2']))
        self.assertIn('fact\tlook_list\t2\n', text)

    def test_an_empty_look_list_says_so_and_asks_nothing(self):
        result, text = self.session('short')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('Nothing to look at', result.stdout)
        self.assertIn('fact\tlook_list\t0\n', text)
        self.assertNotIn('??? L1.', result.stdout)

    def test_a_look_list_that_cannot_be_read_is_a_skip_that_says_what_to_do(self):
        for look in (str(self.tmp / 'no-such-page.md'), self.look('# A page with no such section\n')):
            with self.subTest(look=look):
                result, text = self.session('short', look=look)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                found = evidence.smoke_facts(text)
                self.assertEqual(found['automatic']['L.list']['result'], 'skip')
                self.assertIn('look at each entry by hand', found['automatic']['L.list']['note'])
                self.assertNotIn('look_list', text.replace('L.list', ''))

    DEEPER_PAGE = (
        '# What to look at\n\n## To look at\n\n'
        '- PLUG-150: Deeper check voiceover: the rows of Speakers have new\n'
        '  names. Does VoiceOver speak each one?\n'
        '- EDGE-4: In REAPER, add a third filter. Does it play?\n'
        '- PLUG-151, PLUG-152: Deeper check keyboard: the Gain row moved. Does Tab still reach every control?\n'
        '- PLUG-153: Deeper check no-such-check: something changed. Is it right?\n'
    )

    def test_a_look_list_entry_that_names_a_deeper_check_has_its_steps_worked(self):
        result, text = self.session('short', look=self.look(self.DEEPER_PAGE))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        found = evidence.smoke_facts(text)
        due = [*DEEPER['voiceover'], *DEEPER['keyboard']]
        self.assertEqual(sorted(found['answers']), sorted([*SHORT_QUESTIONS, *due, 'L1', 'L2', 'L3', 'L4']))
        self.assertIn('Deeper checks this run asks: voiceover keyboard', result.stdout)
        self.assertNotIn('voiceover', found['omitted'])
        self.assertNotIn('keyboard', found['omitted'])
        self.assertIn('speakers', found['omitted'])
        # The entry is not put as one question: its answer is what the check's own questions came to.
        self.assertNotIn('??? L1.', result.stdout)
        self.assertNotIn('??? L3.', result.stdout)
        self.assertEqual(found['answers']['L1']['result'], 'ok')
        self.assertEqual(
            found['answers']['L1']['note'], 'by its deeper check voiceover: REAPER.M1 ok, GarageBand.M1 ok'
        )
        self.assertIn('Does VoiceOver speak each one?', found['answers']['L1']['label'])
        self.assertIn('by its deeper check keyboard: REAPER.Q5 ok, REAPER.Q8 ok', found['answers']['L3']['note'])
        # An ordinary entry, and one that names no check the script has, are asked as written.
        self.assertIn('??? L2. EDGE-4: In REAPER, add a third filter.', result.stdout)
        self.assertIn('??? L4. PLUG-153: Deeper check no-such-check:', result.stdout)
        self.assertEqual(found['answers']['L4']['note'], '')
        self.assertIn('fact\tlook_list\t4\n', text)
        # The check is worked in both hosts, each in its own part.
        self.assertLess(result.stdout.index('??? REAPER.M1.'), result.stdout.index('== G.'))
        self.assertLess(result.stdout.index('== G.'), result.stdout.index('??? GarageBand.M1.'))

    def test_a_deeper_check_not_all_ok_keeps_its_entry_unanswered(self):
        result, text = self.session('short', 'skip\n' * 200, look=self.look(self.DEEPER_PAGE))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        found = evidence.smoke_facts(text)
        self.assertEqual(found['answers']['L1']['result'], 'skip')
        self.assertEqual(
            found['answers']['L1']['note'], 'by its deeper check voiceover: REAPER.M1 skip, GarageBand.M1 skip'
        )
        # A step that nobody worked leaves nothing to read in the Convolver log.
        for key, step in (('F1.rate', 'F1'), ('G1.version', 'G1.window'), ('G2.rate', 'G2')):
            self.assertEqual(
                found['automatic'][key],
                {
                    'result': 'skip',
                    'label': found['automatic'][key]['label'],
                    'note': f'{step} was not answered ok',
                },
            )

    def test_the_scripts_own_reaper_does_not_stand_for_a_person(self):
        # The run of 1.6.19 as it was: the scripts ran REAPER, whose plug-in
        # wrote the Convolver log, and nobody opened a host. Each line is dated
        # when it is written, so this holds the "since" of the check: lines
        # from before a part, and from the script inside it, show nothing of
        # the steps by hand that follow.
        for name in ('installer', 'open'):
            text = (self.bin / name).read_text(encoding='utf-8')
            (self.bin / name).write_text(text.replace(self.hosts, ''), encoding='utf-8')
        part = self.scripted(
            {
                'previous': self.findings(self.PREVIOUS_KEYS),
                'upgrade': self.findings(self.UPGRADE_KEYS),
                'ready': 'script.project\tpass\tsaved\n',
                'intel': self.findings(self.INTEL_KEYS),
            },
            logs=True,
        )
        _, text = self.session('short', part=part)
        found = evidence.smoke_facts(text)
        self.assertTrue(found['finished'])
        by_hand = sorted(set(SHORT_QUESTIONS) - set(PREVIOUS_QUESTIONS + UPGRADE_QUESTIONS + INTEL_QUESTIONS))
        self.assertEqual(sorted(found['answers']), by_hand)
        self.assertEqual([key for key, answer in found['answers'].items() if answer['result'] == 'ok'], ['C1'])
        for key in set(by_hand) - {'C1'}:
            self.assertTrue(found['answers'][key]['note'].startswith('not observed: '), key)
        # The script's own findings stand, each read from its own REAPER.
        for key in ('B1', 'E1', 'H2'):
            self.assertTrue(evidence.scripted(found, key), key)
        gaps = [evidence.smoke_gap(found, test) for test in evidence.SMOKE_TESTS]
        self.assertEqual(gaps[:2], ['F1 was not confirmed (skip)', 'G1.version was not confirmed (skip)'])
        self.assertEqual(gaps[2:], [None, None])

    def test_reaper_opened_by_hand_is_quit_before_the_script_leaves_the_project_ready(self):
        # reaper_part.py refuses to start beside a REAPER that is open. In
        # part E a person opens it only for a question the script left: the
        # Manual-after-Estimated check, when the look list names it.
        quit_first = "Quit REAPER (don't save) if it is open: a script now leaves the project"
        findings = {
            'previous': self.findings(self.PREVIOUS_KEYS),
            'upgrade': self.findings(self.UPGRADE_KEYS),
            'ready': 'script.project\tpass\tsaved\n',
            'intel': self.findings(self.INTEL_KEYS),
        }
        page = '# What to look at\n\n## To look at\n\n- PLUG-119: Deeper check manual-undo: Undo changed. Right?\n'
        result, _ = self.session('short', part=self.scripted(findings), look=self.look(page))
        self.assertIn('??? E3. ', result.stdout)
        self.assertEqual(result.stdout.count(quit_first), 1)
        # Nothing by hand in part E: REAPER was never opened, so nothing to quit.
        result, _ = self.session('short', part=self.scripted(findings))
        self.assertNotIn(quit_first, result.stdout)
        # A script that could not work part E left it to the person, in REAPER.
        result, _ = self.session('short')
        self.assertEqual(result.stdout.count(quit_first), 1)

    def test_another_hosts_audio_unit_is_not_garagebands(self):
        # auval validates the Audio Unit during the run and REAPER can load it:
        # neither shows that GarageBand was opened.
        for host in ('auval', 'auvaltool', 'REAPER'):
            with self.subTest(host=host), mock.patch.dict(os.environ, FAKE_UNIT_HOST=host):
                _, text = self.session('short')
                found = evidence.smoke_facts(text)
                self.assertEqual(found['answers']['F1']['result'], 'ok')
                for key in GARAGEBAND_STEPS:
                    self.assertIn('in GarageBand since', found['answers'][key]['note'], key)
                self.assertEqual(found['automatic']['G1.version']['result'], 'skip')

    def test_a_skip_the_step_asks_for_does_not_hold_its_deeper_check(self):
        # GarageBand does not let its window be resized, and Q6/Q7 says to skip then.
        page = '# What to look at\n\n## To look at\n\n- HOST-1: Deeper check window-layout: never whole. Whole?\n'
        first, _ = self.session('short', look=self.look(page))
        self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
        _, text = self.session(
            'short',
            self.answers_but(first.stdout, 'GarageBand.Q6/Q7', 'skip GarageBand fixed size'),
            look=self.look(page),
        )
        found = evidence.smoke_facts(text)
        self.assertEqual(found['answers']['GarageBand.Q6/Q7']['result'], 'skip')
        self.assertEqual(found['answers']['L1']['result'], 'ok')
        self.assertIn('GarageBand.Q6/Q7 skip', found['answers']['L1']['note'])
        # The same skip in REAPER, which does resize, leaves the entry unanswered.
        _, text = self.session('short', self.answers_but(first.stdout, 'REAPER.Q6/Q7', 'skip'), look=self.look(page))
        self.assertEqual(evidence.smoke_facts(text)['answers']['L1']['result'], 'skip')

    def test_the_kind_of_reaper_is_read_before_convolver_is_there(self):
        # Without the script's answer, H.intel is read in Activity Monitor
        # before Convolver is in REAPER, so the Convolver log has no say in it.
        for name in ('installer', 'open'):
            text = (self.bin / name).read_text(encoding='utf-8')
            (self.bin / name).write_text(text.replace(self.hosts, ''), encoding='utf-8')
        _, text = self.session('short')
        found = evidence.smoke_facts(text)
        self.assertEqual(found['answers']['H.intel'], {'result': 'ok', 'label': "REAPER's Kind is Intel?", 'note': ''})
        self.assertTrue(found['answers']['H2']['note'].startswith('not observed: '))

    def test_an_ok_for_a_host_that_wrote_nothing_in_the_convolver_log_is_not_taken(self):
        # jrp's run of 1.6.19: every question ok, and no host had run but for the scripts.
        for name in ('installer', 'open'):
            text = (self.bin / name).read_text(encoding='utf-8')
            self.assertIn(self.hosts, text)
            (self.bin / name).write_text(text.replace(self.hosts, ''), encoding='utf-8')
        result, text = self.session('short')
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        found = evidence.smoke_facts(text)
        self.assertTrue(found['finished'])
        self.assertEqual(sorted(found['answers']), sorted(SHORT_QUESTIONS))
        # The installer needs no host, nor does REAPER's Kind in Activity Monitor; every other step does.
        self.assertEqual(found['answers']['C1'], {'result': 'ok', 'label': found['answers']['C1']['label'], 'note': ''})
        for key in set(SHORT_QUESTIONS) - {'C1', 'H.intel'}:
            self.assertEqual(found['answers'][key]['result'], 'skip', key)
            self.assertTrue(found['answers'][key]['note'].startswith('not observed: answered ok, but the'), key)
        self.assertIn('no line from Convolver 1.2.2 in REAPER since', found['answers']['B1']['note'])
        self.assertIn('no line from Convolver 1.3.0 in REAPER since', found['answers']['F1']['note'])
        self.assertIn('no line from Convolver 1.3.0 in GarageBand since', found['answers']['G2']['note'])
        self.assertEqual(result.stdout.count('Not taken as ok:'), len(SHORT_QUESTIONS) - 2)
        for test in evidence.SMOKE_TESTS:
            self.assertIsNotNone(evidence.smoke_gap(found, test))

    def test_an_audio_unit_the_installer_left_behind_is_no_garageband_evidence(self):
        # REL-57: the echo is heard and every answer is ok, from the old build.
        installer = self.bin / 'open'
        text = installer.read_text(encoding='utf-8')
        self.stand_in('open', text.replace(' Components/Convolver.component', ''))
        result, text = self.session('short')
        self.assertNotEqual(result.returncode, 0)
        found = evidence.smoke_facts(text)
        self.assertEqual(found['failed'], ['Audio Unit is 1.3.0'])
        self.assertEqual(found['automatic']['C.au']['note'], '1.2.2')
        gaps = {test['host'] + test['formats'][0]: evidence.smoke_gap(found, test) for test in evidence.SMOKE_TESTS}
        self.assertEqual(gaps['GarageBandau'], 'C.au did not confirm installed version 1.3.0')
        # GarageBand's lines in the Convolver log are the old build's, so no ok is taken there.
        self.assertIn('no line from Convolver 1.3.0 in GarageBand since', found['answers']['G2']['note'])
        self.assertEqual(found['automatic']['G1.version']['result'], 'skip')
        self.assertEqual(found['answers']['F1']['result'], 'ok')

    def test_stopping_in_the_intel_part_puts_the_plugins_back(self):
        asked = SHORT_QUESTIONS.index('H.intel') + 3  # Stops in part H, among its questions.
        for own, expected in (('1.2.0', ('1.3.0', 'arm64')), ('9.0.0', None)):
            with self.subTest(own=own):
                pauses = 2  # Quitting REAPER and GarageBand.
                result, text = self.session('short', 'ok\n' * (asked + pauses), own=own)
                self.assertNotEqual(result.returncode, 0)
                found = evidence.smoke_facts(text)
                self.assertIn('H.intel', found['answers'])
                self.assertNotIn('H1.window', found['answers'])
                self.assertFalse(found['finished'])
                self.assertEqual(self.installed('Components/Convolver.component'), ('1.3.0', 'arm64'))
                if expected:
                    self.assertEqual(self.installed('VST3/Convolver.vst3'), expected)
                else:
                    plist = self.plugin('VST3/Convolver.vst3') / 'Info.plist'
                    self.assertEqual(plist.read_text(encoding='utf-8').strip(), own)

    def test_running_again_in_the_same_folder_keeps_the_earlier_run_whole(self):
        # The candidates are in FOLDER, so a second run there is the easy
        # one: the first run's answers, log and work folder, where the
        # project saved with the previous release is, must still be there.
        self.log.parent.mkdir(parents=True, exist_ok=True)
        self.log.write_text('the log as it was before any session\n', encoding='utf-8')
        pathlib.Path(f'{self.log}.old').write_text('its older part\n', encoding='utf-8')
        first, results = self.session('short')
        self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
        log = (self.folder / 'smoke-log.txt').read_text(encoding='utf-8')
        saved = self.folder / 'work' / 'saved-with-1.2.2.rpp'
        saved.write_text('the project saved with the previous release', encoding='utf-8')
        (self.folder / 'screenshots').mkdir(exist_ok=True)
        (self.folder / 'screenshots' / 'window.png').write_text('a picture', encoding='utf-8')
        kept = sorted(path.name for path in self.folder.iterdir() if 'candidate' in path.name)

        second, again = self.session('short', 'ok\n' * 12)
        self.assertNotEqual(second.returncode, 0)
        folders = sorted(self.folder.glob('earlier-*'))
        self.assertEqual(len(folders), 1)
        earlier = folders[0]
        self.assertRegex(earlier.name, r'^earlier-\d{8}-\d{6}$')
        self.assertEqual((earlier / 'smoke-results.tsv').read_text(encoding='utf-8'), results)
        self.assertEqual((earlier / 'smoke-log.txt').read_text(encoding='utf-8'), log)
        self.assertEqual(
            (earlier / 'work' / saved.name).read_text(encoding='utf-8'), 'the project saved with the previous release'
        )
        self.assertTrue((earlier / 'convolver-log.txt').is_file())
        # The person's own log as the first run kept it, which the second
        # run's copy of the log it found (the first session's) would replace.
        self.assertEqual(
            (earlier / 'convolver-log-before.txt').read_text(encoding='utf-8'), 'the log as it was before any session\n'
        )
        self.assertEqual((earlier / 'convolver-log-before.old.txt').read_text(encoding='utf-8'), 'its older part\n')
        self.assertEqual((earlier / 'screenshots' / 'window.png').read_text(encoding='utf-8'), 'a picture')
        self.assertIn(
            f"An earlier run's results were in this folder. They are now in {earlier}, unchanged.", second.stdout
        )
        # The new run's own record is the unfinished one, and the candidates stayed.
        self.assertFalse(evidence.smoke_facts(again)['finished'])
        self.assertTrue(evidence.smoke_facts(results)['finished'])
        self.assertEqual(sorted(path.name for path in self.folder.iterdir() if 'candidate' in path.name), kept)

        # A third run in the same second as the second gets a folder of its own.
        self.stand_in('date', f'case "$*" in +%Y%m%d-%H%M%S) echo {earlier.name[8:]} ;; *) exec /bin/date "$@" ;; esac')
        third, _ = self.session('short')
        self.assertEqual(third.returncode, 0, third.stdout + third.stderr)
        self.assertEqual(
            sorted(path.name for path in self.folder.glob('earlier-*')), [earlier.name, f'{earlier.name}-2']
        )
        self.assertEqual((earlier / 'smoke-results.tsv').read_text(encoding='utf-8'), results)
        self.assertEqual((self.folder / f'{earlier.name}-2' / 'smoke-results.tsv').read_text(encoding='utf-8'), again)

    def test_a_start_that_got_nowhere_leaves_no_folder_behind(self):
        # Without candidates the script stops at once: its log and its empty
        # results are not worth keeping, and the next start writes over them.
        for package in self.folder.rglob('*.pkg'):
            package.rename(package.with_suffix('.away'))
        for _ in range(2):
            result = subprocess.run(
                ['bash', str(self.script), str(self.folder)],
                check=False,
                env=dict(os.environ, HOME=str(self.home), PATH=f'{self.bin}{os.pathsep}{os.environ["PATH"]}'),
                capture_output=True,
                text=True,
                timeout=60,
            )
            self.assertEqual(result.returncode, 1)
            self.assertEqual(list(self.folder.glob('earlier-*')), [])

    def test_earlier_results_that_cannot_be_moved_stop_the_run_untouched(self):
        self.assertEqual(self.session('short')[0].returncode, 0)
        results = (self.folder / 'smoke-results.tsv').read_text(encoding='utf-8')
        self.stand_in('mkdir', 'case "$*" in */earlier-*) exit 1 ;; esac\nexec /bin/mkdir "$@"')
        result, text = self.session('short')
        self.assertEqual(result.returncode, 1)
        self.assertIn('could not be made to keep them in', result.stderr)
        self.assertIn('Nothing was changed.', result.stderr)
        self.assertEqual(text, results)
        self.assertTrue((self.folder / 'work').is_dir())

    def test_a_move_refused_part_way_puts_the_earlier_run_back(self):
        # All of an earlier run moves or none does: half of it in each place
        # would be found by nobody.
        self.assertEqual(self.session('short')[0].returncode, 0)
        before = sorted(path.name for path in self.folder.iterdir())
        results = (self.folder / 'smoke-results.tsv').read_text(encoding='utf-8')
        self.stand_in('mv', 'case "$1" in */work) echo "mv: refused" >&2; exit 1 ;; esac\nexec /bin/mv "$@"')
        for _ in range(2):
            result, text = self.session('short')
            self.assertEqual(result.returncode, 1)
            self.assertIn('its work could not be moved to', result.stderr)
            self.assertIn('Nothing was changed.', result.stderr)
            self.assertEqual(text, results)
            self.assertEqual(sorted(path.name for path in self.folder.iterdir()), before)
        # What could not be put back is said, and nothing is removed.
        self.stand_in(
            'mv',
            'case "$1" in */work) exit 1 ;; */earlier-*/smoke-log.txt) exit 1 ;; esac\nexec /bin/mv "$@"',
        )
        result, text = self.session('short')
        self.assertEqual(result.returncode, 1)
        self.assertNotIn('Nothing was changed.', result.stderr)
        (earlier,) = self.folder.glob('earlier-*')
        self.assertIn(f'Nothing of them was lost, but part is now in {earlier}.', result.stderr)
        self.assertEqual([path.name for path in earlier.iterdir()], ['smoke-log.txt'])
        self.assertEqual(text, results)

    def test_a_session_that_stops_early_keeps_its_answers_and_is_no_evidence(self):
        # A finished session's record in the same folder must not survive.
        self.assertEqual(self.session('short')[0].returncode, 0)
        result, text = self.session('short', 'ok\n' * 12)
        self.assertNotEqual(result.returncode, 0)
        found = evidence.smoke_facts(text)
        self.assertFalse(found['finished'])
        self.assertIn('E1', found['answers'])
        for test in evidence.SMOKE_TESTS:
            self.assertEqual(evidence.smoke_gap(found, test), 'the smoke session is incomplete')

    def test_without_rosetta_the_intel_checks_are_skipped_and_say_so(self):
        self.stand_in('arch', 'exit 1')
        result, text = self.session('short')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        found = evidence.smoke_facts(text)
        self.assertEqual(found['automatic']['H.vst3']['result'], 'skip')
        self.assertNotIn('H1', found['answers'])
        self.assertEqual(evidence.smoke_gap(found, evidence.SMOKE_TESTS[2]), 'H.vst3 was skipped (Rosetta unavailable)')
        gaps = [evidence.smoke_gap(found, test) for test in evidence.SMOKE_TESTS]
        self.assertEqual([gap is None for gap in gaps], [True, True, False, False])


if __name__ == '__main__':
    unittest.main()
