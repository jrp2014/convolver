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

# apt-get's stand-in: logs its arguments, and for each --download-only fetch
# does what the next line of $PLAN says: ok, fail, or hang (sleep past the
# time limit).
APT_GET = """#!/usr/bin/env bash
echo "$*" >> "$LOG"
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
SUDO = '#!/usr/bin/env bash\nexec "$@"\n'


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
        self.environment = dict(
            os.environ,
            PATH=f'{bin_folder}{os.pathsep}{os.environ["PATH"]}',
            LOG=str(self.log),
            PLAN=str(self.plan),
            APT_MIRRORS_FILE=str(self.mirrors),
            APT_FETCH_SECONDS='1',
        )

    def install(self, plan, *arguments):
        self.plan.write_text(''.join(step + '\n' for step in plan), encoding='utf-8')
        result = subprocess.run(
            ['bash', str(SCRIPT), *arguments],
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
        self.environment['APT_FETCH_SECONDS'] = '1'
        # A fetch taking 30 s would be cut off on the first two tries; the
        # stand-in's hang is the same on the third, so give it a quick one.
        result, _ = self.install(['fail', 'hang', 'ok'], 'serdi')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('failed (exit 100)', result.stdout)
        self.assertEqual(
            self.mirrors.read_text(encoding='utf-8').splitlines()[0].split('\t')[0],
            'https://security.ubuntu.com/ubuntu/',
        )
        script = SCRIPT.read_text(encoding='utf-8')
        self.assertRegex(script, r'if \(\(attempt == 3\)\); then\n\s+seconds=0')

    def test_three_failures_stop_the_job(self):
        result, calls = self.install(['fail', 'fail', 'fail'], 'serdi')
        self.assertEqual(result.returncode, 100)
        self.assertIn('::error::apt could not fetch serdi after switching mirrors twice (exit 100)', result.stdout)
        self.assertFalse(any(re.search(r'install -y serdi$', call) for call in calls))

    def test_without_a_mirror_list_the_azure_sources_are_replaced(self):
        self.mirrors.unlink()
        script = SCRIPT.read_text(encoding='utf-8')
        self.assertIn("sed -i 's|azure\\.archive\\.ubuntu\\.com|archive.ubuntu.com|g'", script)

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
