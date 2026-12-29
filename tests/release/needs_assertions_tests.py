# SPDX-License-Identifier: GPL-2.0-or-later
"""Every package check that asserts refuses Python without assertions (REL-66)."""

import ast
import os
import subprocess
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
# Runs a script as its own program; winreg, which two of them import first,
# exists only on Windows.
RUN = """
import runpy, sys, types
sys.modules.setdefault('winreg', types.ModuleType('winreg'))
sys.path.insert(0, sys.argv[1])
sys.argv = [sys.argv[2], '--help']
runpy.run_path(sys.argv[0], run_name='__main__')
"""


def asserting_programs():
    """The programs here that hold an assert statement, tests aside."""
    return [
        path
        for path in sorted(HERE.glob('*.py'))
        if not path.name.endswith('_tests.py')
        and any(isinstance(node, ast.Assert) for node in ast.walk(ast.parse(path.read_text(encoding='utf-8'))))
    ]


def start(path, *options, **environment):
    return subprocess.run(
        [sys.executable, *options, '-c', RUN, str(HERE), str(path)],
        capture_output=True,
        text=True,
        env={**{name: value for name, value in os.environ.items() if name != 'PYTHONOPTIMIZE'}, **environment},
        timeout=60,
        check=False,
    )


class NeedsAssertionsTests(unittest.TestCase):
    def test_programs_that_assert_refuse_optimisation(self):
        programs = asserting_programs()
        self.assertIn(HERE / 'lv2_bundle.py', programs)
        self.assertIn(HERE / 'clean_machine.py', programs)
        for path in programs:
            for options, environment in ((['-O'], {}), ([], {'PYTHONOPTIMIZE': '1'})):
                with self.subTest(program=path.name, options=options, environment=environment):
                    result = start(path, *options, **environment)
                    self.assertEqual(result.returncode, 1, result.stderr)
                    self.assertIn('Nothing was checked', result.stderr)
                    self.assertEqual(result.stdout, '')

    def test_they_start_with_assertions_on(self):
        for path in asserting_programs():
            with self.subTest(program=path.name):
                self.assertNotIn('Nothing was checked', start(path).stderr)


if __name__ == '__main__':
    unittest.main()
