#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for scripts/apt_install.sh (CI-99): a slow or failing mirror is
dropped and the fetch tried again, with stand-ins for sudo and apt-get."""

import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'scripts' / 'apt_install.sh'

# apt-get's stand-in: logs its arguments, fails while an earlier one it left
# running still holds the lock, as apt's does, and for each --download-only fetch
# does what the next line of $PLAN says: ok, fail, or hang (sleep past the
# time limit). Its update fails, as apt's does, while a source file still
# names $BLOCKED, a host answering 403 (CI-123).
APT_GET = """#!/usr/bin/env bash
echo "${TIMED_FETCH:-}$*" >> "$LOG"
if [[ -s $LOCK ]] && kill -0 "$(<"$LOCK")" 2>/dev/null; then
  echo "E: Could not get lock $LOCK. It is held by process $(<"$LOCK") (apt-get)" >&2
  exit 100
fi
echo $$ > "$LOCK"
if [[ " $* " == *" update "* && -n ${BLOCKED:-} ]] &&
  cat "$APT_SOURCES_DIR"/*.list "$APT_SOURCES_DIR"/*.sources 2>/dev/null |
  grep -q -i -E "://${BLOCKED//./[.]}([:/[:space:]]|$)"; then
  echo "Err:6 https://$BLOCKED/ubuntu/26.04/prod resolute InRelease"
  echo "E: Failed to fetch https://$BLOCKED/ubuntu/26.04/prod/dists/resolute/InRelease  403  Forbidden" >&2
  exit 100
fi
if [[ " $* " == *" update "* && -n ${WARNED:-} ]]; then
  echo "W: Failed to fetch https://$WARNED/ubuntu/26.04/prod/dists/resolute/InRelease  403  Forbidden" >&2
fi
if [[ " $* " == *" --download-only "* ]]; then
  step=$(head -n 1 "$PLAN")
  tail -n +2 "$PLAN" > "$PLAN.next" && mv "$PLAN.next" "$PLAN"
  case $step in
    fail) exit 100 ;;
    hang) exec sleep 30 ;;
  esac
fi
exit 0
"""
# sudo's stand-in, as Ubuntu 22.04's sudo 1.9.9 treats a time limit around it
# (CI-145): it passes no TERM on to its command, which a KILL of sudo leaves
# running.
SUDO = """#!/usr/bin/env bash
trap : TERM
set -m
"$@" &
while true; do
  wait $!
  status=$?
  kill -0 $! 2>/dev/null || exit "$status"
done
"""


@unittest.skipUnless(shutil.which('bash') and shutil.which('timeout'), 'needs bash and timeout')
class AptInstall(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        bin_folder = self.folder / 'bin'
        bin_folder.mkdir()
        for name, text in (('apt-get', APT_GET), ('sudo', SUDO)):
            (bin_folder / name).write_text(text, encoding='utf-8')
            (bin_folder / name).chmod(0o755)
        self.log = self.folder / 'log'
        self.plan = self.folder / 'plan'
        self.mirrors = self.folder / 'apt-mirrors.txt'
        self.mirrors.write_text(
            'http://azure.archive.ubuntu.com/ubuntu/\tpriority:1\n'
            'https://archive.ubuntu.com/ubuntu/\tpriority:2\n'
            'https://security.ubuntu.com/ubuntu/\tpriority:3\n',
            encoding='utf-8',
        )
        self.sources = self.folder / 'sources.list.d'
        self.sources.mkdir()
        (self.sources / 'microsoft-prod.list').write_text(
            'deb [arch=amd64] https://packages.microsoft.com/ubuntu/26.04/prod resolute main\n', encoding='utf-8'
        )
        (self.sources / 'ubuntu.sources').write_text(
            'Types: deb\nURIs: mirror+file:/etc/apt/apt-mirrors.txt\nSuites: resolute\n', encoding='utf-8'
        )
        self.environment = dict(
            os.environ,
            APT_SOURCES_DIR=str(self.sources),
            PATH=f'{bin_folder}{os.pathsep}{os.environ["PATH"]}',
            LOG=str(self.log),
            PLAN=str(self.plan),
            LOCK=str(self.folder / 'lock'),
            APT_MIRRORS_FILE=str(self.mirrors),
            APT_FETCH_SECONDS='1',
        )

    def install(self, plan, *arguments, script=SCRIPT):
        self.plan.write_text(''.join(step + '\n' for step in plan), encoding='utf-8')
        result = subprocess.run(
            ['bash', str(script), *arguments],
            env=self.environment,
            capture_output=True,
            text=True,
            timeout=120,
            check=False,
        )
        calls = self.log.read_text(encoding='utf-8').splitlines() if self.log.exists() else []
        return result, calls

    def test_a_good_mirror_installs_as_before(self):
        result, calls = self.install(['ok'], '--no-install-recommends', 'ardour', 'ninja-build')
        self.assertEqual(result.returncode, 0, result.stderr)
        options = '-o Acquire::Retries=3 -o Acquire::http::Timeout=30 -o Acquire::https::Timeout=30'
        self.assertEqual(
            calls,
            [
                f'{options} update',
                f'{options} install -y --download-only --no-install-recommends ardour ninja-build',
                f'{options} install -y --no-install-recommends ardour ninja-build',
            ],
        )
        self.assertNotIn('::warning::', result.stdout)
        self.assertEqual(len(self.mirrors.read_text(encoding='utf-8').splitlines()), 3)

    def test_a_slow_mirror_is_dropped(self):
        result, calls = self.install(['hang', 'ok'], 'libsndfile1-dev')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('did not finish within 1 s, try 1 of 3', result.stdout)
        self.assertIn('Dropping the Ubuntu mirror http://azure.archive.ubuntu.com/ubuntu/', result.stdout)
        self.assertTrue(self.mirrors.read_text(encoding='utf-8').startswith('https://archive.ubuntu.com/'))
        self.assertEqual(sum('--download-only' in call for call in calls), 2)
        self.assertTrue(calls[-1].endswith('install -y libsndfile1-dev'))

    def test_the_last_try_has_no_time_limit(self):
        # Record the actual bounded updates and downloads, then run GNU timeout.
        wrapper = self.folder / 'bin/timeout'
        wrapper.write_text(
            '#!/usr/bin/env bash\nexport TIMED_FETCH="bounded "\nexec "$REAL_TIMEOUT" "$@"\n', encoding='utf-8'
        )
        wrapper.chmod(0o755)
        self.environment['REAL_TIMEOUT'] = shutil.which('timeout')
        result, calls = self.install(['fail', 'hang', 'ok'], 'serdi')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('failed (exit 100)', result.stdout)
        self.assertEqual(
            self.mirrors.read_text(encoding='utf-8').splitlines()[0].split('\t')[0],
            'https://security.ubuntu.com/ubuntu/',
        )
        fetches = [call for call in calls if call.endswith(' update') or '--download-only' in call]
        self.assertEqual([call.startswith('bounded ') for call in fetches], [True] * 4 + [False] * 2)

    def test_three_failures_stop_the_job(self):
        result, calls = self.install(['fail', 'fail', 'fail'], 'serdi')
        self.assertEqual(result.returncode, 100)
        self.assertIn('::error::apt could not fetch serdi in three tries (exit 100)', result.stdout)
        self.assertFalse(any(re.search(r'install -y serdi$', call) for call in calls))

    def test_a_failing_source_outside_ubuntu_is_turned_off(self):
        # 20 December 2026: packages.microsoft.com answered 403 and the
        # script dropped two good Ubuntu mirrors before giving up.
        self.environment['BLOCKED'] = 'packages.microsoft.com'
        result, calls = self.install(['ok'], 'libfftw3-dev', 'clang')
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn(
            'apt could not fetch from packages.microsoft.com, a source outside Ubuntu that these packages do not '
            'need; turning off microsoft-prod.list for this job (CI-123).',
            result.stdout,
        )
        self.assertIn('try 1 of 3; trying again without that source', result.stdout)
        self.assertNotIn('Dropping the Ubuntu mirror', result.stdout)
        self.assertEqual(len(self.mirrors.read_text(encoding='utf-8').splitlines()), 3)
        self.assertEqual(
            sorted(p.name for p in self.sources.iterdir()), ['microsoft-prod.list.disabled', 'ubuntu.sources']
        )
        self.assertEqual(sum(call.endswith(' update') for call in calls), 2)
        self.assertTrue(calls[-1].endswith('install -y libfftw3-dev clang'))

    def test_a_source_without_a_trailing_slash_is_found(self):
        # The outside review of 21 December 2026: a source naming the
        # repository without a path (or in a deb822 file) was not found, so
        # the script dropped two good mirrors and failed. A host that only
        # begins with the failing one is left alone.
        self.environment['BLOCKED'] = 'packages.microsoft.com'
        (self.sources / 'microsoft-prod.list').write_text(
            'deb [arch=amd64] https://packages.microsoft.com resolute main\n', encoding='utf-8'
        )
        (self.sources / 'microsoft-edge.sources').write_text(
            'Types: deb\nURIs: https://Packages.Microsoft.com\nSuites: stable\n', encoding='utf-8'
        )
        (self.sources / 'other.list').write_text(
            'deb https://packages.microsoft.community/x y main\n', encoding='utf-8'
        )
        result, _ = self.install(['ok'], 'serdi')
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertNotIn('Dropping the Ubuntu mirror', result.stdout)
        self.assertEqual(
            sorted(p.name for p in self.sources.iterdir()),
            ['microsoft-edge.sources.disabled', 'microsoft-prod.list.disabled', 'other.list', 'ubuntu.sources'],
        )

    def test_a_warning_from_an_update_that_worked_turns_nothing_off(self):
        # apt can warn of a failed source and still update; a later failed
        # download is the mirror's, so the mirror is switched.
        self.environment['WARNED'] = 'packages.microsoft.com'
        result, _ = self.install(['fail', 'ok'], 'serdi')
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn('Dropping the Ubuntu mirror http://azure.archive.ubuntu.com/ubuntu/', result.stdout)
        self.assertNotIn('turning off', result.stdout)
        self.assertTrue((self.sources / 'microsoft-prod.list').exists())

    def test_a_failing_ubuntu_mirror_is_not_taken_for_an_outside_source(self):
        # A failed fetch from an Ubuntu host switches the mirror, as before,
        # and turns no source off.
        self.environment['BLOCKED'] = 'azure.archive.ubuntu.com'
        (self.sources / 'ubuntu.sources').write_text(
            'Types: deb\nURIs: http://azure.archive.ubuntu.com/ubuntu/\nSuites: resolute\n', encoding='utf-8'
        )
        # The stand-in's source file keeps naming the host, so every try
        # fails and the job stops.
        result, _ = self.install(['ok', 'ok', 'ok'], 'serdi')
        self.assertEqual(result.returncode, 100)
        self.assertIn('Dropping the Ubuntu mirror http://azure.archive.ubuntu.com/ubuntu/', result.stdout)
        self.assertNotIn('turning off', result.stdout)
        self.assertTrue((self.sources / 'ubuntu.sources').exists())

    def test_without_a_mirror_list_the_azure_sources_are_replaced(self):
        self.mirrors.unlink()
        # Redirect the runner's absolute paths, including the legacy sources.list.
        script = self.folder / 'install.sh'
        text = SCRIPT.read_text(encoding='utf-8').replace('/etc/apt/', '"$TEST_APT"/')
        # Both BSD and GNU sed accept an explicit backup suffix.
        script.write_text(text.replace('sed -i ', 'sed -i.bak '), encoding='utf-8')
        self.environment.update(TEST_APT=str(self.folder), BLOCKED='azure.archive.ubuntu.com')
        files = [self.folder / 'sources.list', self.sources / 'ubuntu.list', self.sources / 'ubuntu.sources']
        for source in files:
            source.write_text('http://azure.archive.ubuntu.com/ubuntu/', encoding='utf-8')
        result, calls = self.install(['ok'], 'serdi', script=script)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(sum(call.endswith(' update') for call in calls), 2)
        for source in files:
            self.assertEqual(source.read_text(encoding='utf-8'), 'http://archive.ubuntu.com/ubuntu/')

    def test_needs_a_package(self):
        result, _ = self.install([], '--no-install-recommends')
        self.assertEqual(result.returncode, 2)
        self.assertIn('Usage:', result.stderr)


class Callers(unittest.TestCase):
    def test_workflows_install_ubuntu_packages_through_it(self):
        """Every sudo apt-get install in the test and candidate workflows
        goes through the script (CI-99); the clean-machine containers, which
        have no sudo, and the newest-compiler action's own LLVM source are
        left alone."""
        for workflow in sorted((ROOT / '.github/workflows').glob('*.yml')):
            text = workflow.read_text(encoding='utf-8')
            with self.subTest(workflow=workflow.name):
                self.assertNotIn('sudo apt-get install', text)
                self.assertNotIn('sudo apt-get update', text)


if __name__ == '__main__':
    unittest.main()
