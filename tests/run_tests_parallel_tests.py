#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""scripts/run_tests_parallel.py runs each test once and reports every failure (CI-130)."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RUNNER = Path(__file__).resolve().parents[1] / 'scripts' / 'run_tests_parallel.py'

SAMPLE = """
import unittest
from pathlib import Path

class First(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.ready = True

    def test_one(self):
        self.assertTrue(self.ready)
        with (Path(__file__).parent / 'ran').open('a') as ran:
            ran.write('one\\n')

    @unittest.skip('not here')
    def test_skipped(self):
        self.fail('a skipped test ran')

class Second(unittest.TestCase):
    def test_two(self):
        with (Path(__file__).parent / 'ran').open('a') as ran:
            ran.write('two\\n')
"""
FAILURES = """
    def test_wrong(self):
        self.assertEqual('expected', 'found')

    def test_broken(self):
        raise OSError('no disk')

class Unready(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        raise RuntimeError('class setup failed')

    def test_never_reached(self):
        pass
"""


class RunTestsParallel(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.file = Path(folder.name) / 'sample_tests.py'

    def run_file(self, text):
        self.file.write_text(text, encoding='utf-8')
        return subprocess.run(
            [sys.executable, str(RUNNER), str(self.file), '--jobs', '2'], capture_output=True, text=True, check=False
        )

    def test_every_test_runs_once(self):
        result = self.run_file(SAMPLE)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(sorted((self.file.parent / 'ran').read_text(encoding='utf-8').split()), ['one', 'two'])
        self.assertIn('Ran 3 tests', result.stdout)
        self.assertIn('0 failed, 1 skipped', result.stdout)

    def test_failures_errors_and_class_setup_fail_the_run_with_their_output(self):
        result = self.run_file(SAMPLE + FAILURES)
        self.assertEqual(result.returncode, 1)
        self.assertIn('3 failed', result.stdout)
        for expected in ("'expected' != 'found'", 'OSError: no disk', 'class setup failed'):
            self.assertIn(expected, result.stderr)

    def test_a_file_without_tests_or_that_cannot_load_fails(self):
        self.assertIn('defines no tests', self.run_file('import unittest\n').stderr)
        for text in ('import unittest\n', 'import no_such_module\n'):
            with self.subTest(text=text):
                self.assertNotEqual(self.run_file(text).returncode, 0)

    def test_zero_jobs_clamps_to_one(self):
        self.file.write_text(SAMPLE, encoding='utf-8')
        result = subprocess.run(
            [sys.executable, str(RUNNER), str(self.file), '--jobs', '0'], capture_output=True, text=True, check=False
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('on 1 processes:', result.stdout)


if __name__ == '__main__':
    unittest.main()
