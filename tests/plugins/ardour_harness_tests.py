#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check how the LV2 and VST3 tests create Ardour sessions without running Ardour."""

import contextlib
import importlib.util
import io
import pathlib
import signal
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location('ardour_tests', HERE / 'ardour_tests.py')
ardour_tests = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(ardour_tests)


class NewSession(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.session = pathlib.Path(folder.name)
        self.environment = {'HOME': str(self.session)}
        self.tool = 'ardour9-new_session'

    def create(self, returncode=0, stderr=''):
        output = f"Created session in '{self.session}'\n"
        (self.session / 'mono.ardour').touch()
        result = subprocess.CompletedProcess([], returncode, output, stderr)
        with patch.object(subprocess, 'run', return_value=result) as launch, contextlib.redirect_stdout(io.StringIO()):
            ardour_tests.new_session(self.tool, self.environment, self.session, 'mono', 1)
        launch.assert_called_once()
        return launch.call_args.kwargs['env']

    def test_only_session_creation_skips_midi_patch_files(self):
        self.assertEqual(self.create(), {'HOME': str(self.session), 'ARDOUR_NO_PATCHFILES': '1'})
        self.assertEqual(self.environment, {'HOME': str(self.session)})

    def test_abort_fails_even_after_saving_the_session(self):
        for message in ('FATAL: exception not rethrown', 'pure virtual method called'):
            with self.subTest(message=message), self.assertRaisesRegex(SystemExit, f'exit code {-signal.SIGABRT}'):
                self.create(-signal.SIGABRT, message)

    def test_fatal_diagnostic_can_race_with_normal_exit(self):
        with self.assertRaisesRegex(SystemExit, 'FATAL'):
            self.create(0, 'FATAL: exception not rethrown\n')


if __name__ == '__main__':
    unittest.main()
