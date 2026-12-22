#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the Ardour test's session creation and export, and the newest Ardour's build, without Ardour."""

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
BUILD_SPEC = importlib.util.spec_from_file_location('ardour_build', HERE / 'ardour_build.py')
ardour_build = importlib.util.module_from_spec(BUILD_SPEC)
BUILD_SPEC.loader.exec_module(ardour_build)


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


class Export(unittest.TestCase):
    def export(self, outcome):
        with patch.object(subprocess, 'run', side_effect=[outcome]) as launch, contextlib.redirect_stdout(
            io.StringIO()
        ):
            ardour_tests.export('ardour9-export', {}, pathlib.Path('out.wav'), pathlib.Path('session'), 'mono')
        return launch

    def test_one_attempt_that_succeeds(self):
        self.assertEqual(self.export(subprocess.CompletedProcess([], 0, '', '')).call_count, 1)

    def test_a_crash_fails_at_once(self):
        with self.assertRaisesRegex(SystemExit, f'exit code {-signal.SIGABRT}'):
            self.export(subprocess.CompletedProcess([], -signal.SIGABRT, '', 'double free or corruption'))

    def test_a_hang_fails(self):
        with self.assertRaisesRegex(SystemExit, 'did not finish in 120 s'):
            self.export(subprocess.TimeoutExpired('ardour9-export', 120))


class Build(unittest.TestCase):
    def test_fixes_for_older_releases_are_named_for_deletion(self):
        fixes = {'9.12': [], '9.13': []}
        self.assertEqual(ardour_build.stale_fixes('9.12', fixes), [])
        self.assertEqual(ardour_build.stale_fixes('9.13', fixes), ['9.12'])
        self.assertEqual(ardour_build.stale_fixes('10.0', fixes), ['9.12', '9.13'])

    def test_a_fix_for_a_file_the_tag_has_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            (pathlib.Path(folder) / 'present.h').touch()
            with self.assertRaisesRegex(SystemExit, 'already has present.h'):
                ardour_build.apply_fixes(folder, '9.12', {'9.12': [('present.h', '0' * 40)]})

    def test_newest_release_ignores_other_tags(self):
        listing = ''.join(
            f'{commit}\trefs/tags/{tag}\n'
            for commit, tag in [('a' * 40, '9.11'), ('b' * 40, '9.12'), ('c' * 40, 'sae-1'), ('d' * 40, '2.0beta11.1')]
        )
        self.assertEqual(ardour_build.newest(lambda remote: listing), ('9.12', '9.12', 'b' * 40))

    def test_runtime_packages_name_what_the_prefix_loads(self):
        with tempfile.TemporaryDirectory() as folder:
            prefix = pathlib.Path(folder)
            (prefix / 'lib').mkdir()
            (prefix / 'lib' / 'libpbd.so.4').write_bytes(b'\x7fELF')
            (prefix / 'bin').mkdir()
            (prefix / 'bin' / 'ardour9-lua').write_text('#!/bin/sh\n', encoding='utf-8')
            ldd = '\tlibpbd.so.4 => not found\n\tlibglib-2.0.so.0 => /usr/lib/libglib-2.0.so.0 (0x1)\n'
            dpkg = (
                'libglib2.0-0t64:amd64: /usr/lib/libglib-2.0.so.0\ndiversion by libc6 from: /usr/lib/libglib-2.0.so.0\n'
            )

            def run(command, **_):
                return subprocess.CompletedProcess(command, 0, ldd if command[0] == 'ldd' else dpkg, '')

            self.assertEqual(ardour_build.runtime_packages(prefix, run), ['libglib2.0-0t64:amd64'])

    def test_a_library_no_package_owns_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            (pathlib.Path(folder) / 'tool').write_bytes(b'\x7fELF')
            ldd = (
                '\tlibglib-2.0.so.0 => /usr/lib/libglib-2.0.so.0 (0x1)\n'
                '\tliblocal.so.1 => /usr/local/lib/liblocal.so.1 (0x2)\n'
            )
            # dpkg -S names what it finds and fails on the rest.
            dpkg = 'libglib2.0-0t64:amd64: /usr/lib/libglib-2.0.so.0\n'

            def run(command, **_):
                return subprocess.CompletedProcess(
                    command, 0 if command[0] == 'ldd' else 1, ldd if command[0] == 'ldd' else dpkg, ''
                )

            with self.assertRaisesRegex(SystemExit, 'no Ubuntu package owns /usr/local/lib/liblocal.so.1'):
                ardour_build.runtime_packages(folder, run)

    def test_a_build_names_both_tag_and_commit_or_neither(self):
        with self.assertRaisesRegex(SystemExit, 'both --tag and --revision'):
            ardour_build.build('prefix', tag='9.12')

    def test_a_moved_tag_is_refused_and_an_earlier_checkout_replaced(self):
        with tempfile.TemporaryDirectory() as folder:
            source = pathlib.Path(folder) / 'ardour-source'
            source.mkdir()
            (source / 'left-over').touch()
            seen = []

            def clone(remote, tag, directory):
                seen.append(directory.exists())
                return 'f' * 40

            with contextlib.ExitStack() as stack:
                stack.enter_context(patch.dict('os.environ', {'RUNNER_TEMP': folder}))
                stack.enter_context(patch.object(ardour_build, 'clone', clone))
                stack.enter_context(self.assertRaisesRegex(SystemExit, 'the tag moved'))
                ardour_build.build(pathlib.Path(folder) / 'prefix', tag='9.12', revision='e' * 40)
            self.assertEqual(seen, [False])

    def test_a_library_nobody_built_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            (pathlib.Path(folder) / 'tool').write_bytes(b'\x7fELF')

            def run(command, **_):
                return subprocess.CompletedProcess(command, 0, '\tlibmissing.so.1 => not found\n', '')

            with self.assertRaisesRegex(SystemExit, 'needs libmissing.so.1'):
                ardour_build.runtime_packages(folder, run)


if __name__ == '__main__':
    unittest.main()
